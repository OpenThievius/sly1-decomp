// SPDX-License-Identifier: CC0-1.0
// The placed objects' models, 0x162890 to 0x167D68 (its .rodata from 0x24A710, its .data from
// 0x2623E0): ReadPlacedObjectModel reads a model from the level stream, the strip-mesh and
// morph-target packet builders, the attachments (start, bind, copy, update, their DMA chain),
// UpdateLinkConstraint and DrawModelPart, ending with the static initialiser that builds the
// default colour g_defaultModelColor (config/us/generated.tsv). Its .rodata provably starts a file:
// game_progress.cpp's range holds the GIF writer's GCC vtable g_gifPacketMethods (its one virtual is
// CloseGifTag), and after it ReadPlacedObjectModel's FLT_MAX at 0x24A710 and the jump tables of
// BuildStripMeshPacket and DrawModelPart; GCC 2.95 writes a file's vtables after all of its
// functions' literals and jump tables (docs/AGENT_WORKFLOW.md, "Finding and proving a file"),
// so the vtable ends game_progress.cpp's .rodata. Its start in the code is a choice: any function
// start from 0x1612E8 (after CloseGifTag) to 0x162890 links to the same bytes, since the
// functions between read no .rodata or .data of either file. The cut is at
// ReadPlacedObjectModel, where this file's data provably begins (chicken_hunt.cpp's precedent);
// the vertex batch before it (0x1619C0 to 0x162890) could belong to either file or to a third.
// The name is ours, after its role.
#include "common.h"
#include "cursor_animator.h"
#include "render_frame.h"
#include "game_clock.h"
#include "asm_functions.h"
#include "cone_volume.h"
#include "attachment.h"
#include "id_lookup_object.h"
#include "placed_object.h"
#include "model_build.h"
#include "world.h"
#include "animation.h"
#include "sound_record.h"
#include "asm_func.h"
#include "vu0.h"
#include "collider.h"
#include "list_iter.h"
#include "packet_writer.h"
#include "game_progress.h"
#include "screen_fade.h"
#include "screen_element.h"
#include "level_info.h"
#include "identity_key.h"
#include "strip_mesh.h"
#include "vertex_batch.h"
#include "shapes.h"
#include "word_copy.h"
#include "camera.h"
#include "object_finder.h"
#include "globals.h"
#include "functions/camera.h"
#include "functions/game_progress.h"
#include "functions/link_constraint.h"
#include "functions/matrix.h"
#include "functions/oscillator.h"
#include "functions/pooled_object.h"
#include "functions/range_record.h"
#include "functions/texture_upload.h"
#include "functions/warp_menu.h"
#include "functions/heap.h"
#include "functions/anim_record.h"
#include "placed_model_parts.h"

// A packet buffer this reader fills (0x24 bytes: the three are 0x24 apart).
struct ModelPacket {
    u8* end;
    u8* begin;
    s32* f08;
    u8* cur;
    u8 pad10[0x24 - 0x10];
};

// A placed object's model, read from the level stream (ReadPlacedObjectModel); its parts, their strips,
// morph targets and link records are model_part.h's.
struct ModelRecord;

// An animator's slot 6 (CursorAnimatorMethods::getOutputs) as the model reader calls it: with the
// model, the part and the strip after the outputs.
typedef void (*AnimatorBindFn)(CursorAnimator* self, s32** outs, ModelRecord* model, ModelPart* part, ModelStrip* strip);

// A strip's packets (BuildPartVifPackets fills the first six words).
struct StripPackets {
    void* firstQwc;
    void* firstBuffer;
    void* firstUnpackCursor;
    void* secondQwc;
    void* secondBuffer;
    void* secondUnpackCursor;
    u8 pad18[0x18];
};

struct ModelPose {
    u32 f0;                 // 0x00
    StripPackets* packets;  // 0x04
    u8 pad08[8];
    f32 f10;                // 0x10
    u8 pad14[0x14];
};

struct ModelRecord {
    s32 nids;               // 0x00
    void* links;            // 0x04
    s32* ids;               // 0x08
    s32 count;              // 0x0C
    ModelPart* parts;       // 0x10
    ModelPose* poses;       // 0x14
    u8 pad18[0x28];
    s32 nweights;           // 0x40
    void* weights;          // 0x44
    void* weightsCopy;      // 0x48
    ModelLink* head;        // 0x4C
    s32 nanimators;         // 0x50
};

// A packet buffer of the model reader, set up where it is declared.
struct StripPacket : ModelPacket {
    StripPacket() { InitPacketWriter((PacketWriter*)this); }
};

struct StripOutputs {
    s32* p[3];
    StripOutputs() { FillMemory(this, 0, sizeof(*this)); }
};

// A pointer into a packet buffer moved with its copy.
// Its arguments are in RemapMeshQueueValues's order (size, start, to).
struct MovedPointer {
    static void Fix(s32* p, u32 size, u8* start, u8* to)
    {
        if (p) {
            u8*& v = *(u8**)p;
            if (v >= start && v < start + size)
                v += to - start;
        }
    }
};

// The VU1 microprograms the packet builders name, the mesh queue's count and the light count.
extern u8 g_flushBatchProgram[];
extern u8 g_stripMeshMode1Program[];
extern u8 g_morphTargetMode0Program[];
extern u8 g_morphTargetMode1Program[];
extern u8 g_morphTargetBlendProgram[];
extern u8 g_morphTargetTailProgram[];
extern u8 g_morphTargetEndProgram[];
extern u8 g_unlitBatchProgram[];
extern u8 g_unlitBatchFinishProgram[];
extern u8 g_unlitKind4BatchProgram[];
extern u8 g_unlitKind4BatchFinishProgram[];
extern u8 g_unlitExtraStreamSecondProgram[];
extern u8 g_litBatchProgram[];
extern u8 g_litBatchSecondProgram[];
extern u8 g_litBatchThirdProgram[];
extern u8 g_litBatchFinishProgram[];
extern u8 g_litBatchSecondFinishProgram[];
extern u8 g_litSkinWeightProgram[];
extern u8 g_litExtraStreamSecondProgram[];
extern u8 g_nodeLinkProgram[];
extern u8 g_skinWeightProgram[];
extern u8 g_positionDeltaProgram[];
extern u8 g_normalDeltaProgram[];
extern u8 g_normalDeltaFinishProgram[];
extern u8 g_extraStreamFirstProgram[];
extern s32 g_meshQueueCount;
extern s32 g_lightCount;

Mat4A MultiplyMatrices(const Mat4A& a, const Mat4A& b);

// This file's functions, named before their definitions.
void BuildAttachmentDmaChain(void* self, void* entry, void* sub, void* ctx);
void CopyAttachmentPart(AttachmentCopy* owner, void* partp, void* recp);
void BuildMorphTargetPacket(MeshBuildState* self, s32 mode, ModelMorph* hdr, s32 n, Vec3* vecs, s32 extra,
                   void* extraData, WeightIndices* ents, Vec3* verts, void* data, PacketWriter* pkt);
void BuildStripMeshPacket(MeshBuildState* self, ModelPart* part, s32 mode, ModelStrip* hdr, StripMesh* mesh,
                   Vec3* vecs, Vec3* nrms, u8 (*tints)[4], MeshUv* uvs, s32 n, VertexRefs* recs,
                   WeightIndices* ents, Vec3* verts, Vec3* vnrms, f32* weights, PacketWriter* pkt,
                   s32** outs);
void BuildLitStripMeshPacket(MeshBuildState* self, ModelPart* part, s32 headerByte, s32 mode, ModelStrip* hdr,
                   StripMesh* mesh, Vec3* vecs, Vec3* nrms, u8 (*tints)[4], MeshUv* uvs,
                   s32 n, VertexRefs* recs, WeightIndices* ents, Vec3* verts, Vec3* vnrms,
                   f32* weights, PacketSlot* pkt, s32** outs);
void BuildPartVifPackets(ModelPart* part, ModelStrip* strip, PartPackets* packets);

// The lights a batch is lit by: CollectLightsForSphere (main_loop.cpp) takes the world, the
// sphere's centre in a1 and its radius in $f12, which this function passes on untouched (the
// caller, trail_ribbon.cpp's builder, sets both), then a mask, a maximum and the three outputs.
s32 CollectLightsForSphere(World* world, const Vec4* centre, f32 radius, u32 skipMask, s32 maxLights, s32* flagged, s32* outCount,
                  LightObject** out);

s32 ReadBufferedU8(BufferedStream* self);
// Declared returning an int, not the definition's u16: with u16, ReadPlacedObjectModel spills its
// values to other stack slots than retail's (ReadTextureTable, in anim_record.cpp, needs the u16).
// So this file does not include functions/buffered_stream.h.
s32 ReadBufferedU16(BufferedStream* self);
s32 ReadBufferedS16(BufferedStream* self);
s32 ReadBufferedS8(BufferedStream* self);
u32 ReadBufferedU32(BufferedStream* self);
f32 ReadBufferedFloat(BufferedStream* r);
void ReadBufferedStreamBytes(BufferedStream* self, s32 remaining, void* out);
void ReadBufferedMatrix4(BufferedStream* self, void* out);
void ReadBufferedVector3(BufferedStream* src, void* dst);
void ReadBufferedVector4(BufferedStream* self, void* out);
void AlignBufferedStreamPosition(BufferedStream* self, s32 n);

// The file's .data, in retail's order, from 0x2623E0.
// g_defaultModelColor is built at startup: the compiler's initialiser and constructor for this
// file are ConstructDefaultRgbaColor and ConstructDefaultRgbaColorAtStartup (config/us/generated.tsv).
ColorWord g_defaultModelColor(0x80101010);
s32 D_002623E4 = 1;
s32 g_morphStmasks[6] = { 0, 1414812756, 1347440720, 1077952576, 0, 0 };
s32 g_morphUnpackAddresses[6] = { -1, 0, 4, 8, 12, 0 };
s32 g_stripStmasks[6] = { 0, 1414812756, 1347440720, 1077952576, 0, 0 };
s32 g_stripUnpackAddresses[6] = { -1, 0, 4, 8, 12, 0 };
s32 g_litStripStmasks[6] = { 0, 1414812756, 1347440720, 1077952576, 0, 0 };
s32 g_litStripUnpackAddresses[5] = { -1, 0, 4, 8, 12 };
s32 D_00262474 = 0x28;

// ReadPlacedObjectModel's per-part flag word: which optional fields follow.
enum ModelPartReadFlag {
    MODEL_PART_COPIES_PART = 0x001,       // copy another part and pose by index, then read a matrix
    MODEL_PART_HAS_POSE_WORD = 0x002,
    MODEL_PART_HAS_SORT_DIST = 0x004,
    MODEL_PART_HAS_FOG_STRENGTH = 0x008,
    MODEL_PART_HAS_OUTER_FADE = 0x010,
    MODEL_PART_HAS_INNER_FADE = 0x020,
    MODEL_PART_HAS_ANIMATOR = 0x040,
    MODEL_PART_HAS_ANGLE_FADE = 0x080,    // a fade by the camera's angle (ModelPartFade)
    MODEL_PART_HAS_LINK = 0x100,          // a ModelLink record
    MODEL_PART_HAS_RADIUS_SCALE = 0x200,
};

// The part defaults; FLT_MAX in the stream means "use the default".
#define MODEL_PART_DEFAULT_OUTER_FADE 1.0e10f
#define MODEL_PART_DEFAULT_INNER_FADE 2000.0f
#define MODEL_FLOAT_MAX 3.402823466e+38f

// Reads a placed object's model from the stream and builds its draw packets; everything is
// allocated in front memory, the per-strip scratch in back memory (marked and popped per strip).
//  1. Header: two bytes (the first becomes each new part's default `skinned`, the second is passed
//     to the lit strip builder), the id count, a link table (0x90 bytes per id) and the ids
//     (s16 each), then the weight table (count byte, raw words, and a front-memory copy).
//  2. Parts (a u16 count; 0x70-byte parts and 0x28-byte poses, in parallel). Each starts with a
//     flag word: bit 0 copies another part and pose by index and reads a new matrix, otherwise the
//     defaults are set (outer fade 1e10, inner fade 2000, dist = float max); the optional fields
//     follow in order, 0x02 a word of the pose, 0x200 radiusScale, 0x04 dist (stored squared with
//     its sign kept, float max kept as is), 0x08 fogStrength, 0x10 the outer and 0x20 the inner
//     fade distance (float max means the default; the inner is then clamped to the outer), 0x40 an
//     animator (counted in nanimators), 0x80 a fade by the camera's angle, 0x100 a link record
//     (owner, id, bone and, when the bone is not -1, four floats and a matrix, three counts),
//     pushed on the model's link list. Then the part's position, radius, an ignored s16,
//     cameraFacing, kind and flags (bytes), and the camera's fog terms for the part.
//  3. A copied part calls CopyAttachmentPart and is done. Otherwise it reads its strips: for each
//     (0x50 bytes) the vectors, normals, tints, UVs and vertex refs, the mesh record (from
//     g_animRecords), up to four bones and their per-vertex weights and, when the model has
//     weights, per-vertex weight indices; it then binds the part's animator, builds the strip's
//     packets in three temporary buffers (BuildLitStripMeshPacket for mesh kind 0,
//     BuildStripMeshPacket for the other kinds), detaches each into front memory and fixes every
//     pointer into the moved packets (the mesh queue, the animator outputs and the strip's extra
//     tables), and builds the VIF packets of the strip.
//  4. Then the part's morph targets (32 bytes each): vectors, extra words, bones and weight
//     indices, built by BuildMorphTargetPacket the same way.
//  5. At the end CollectNonNullRefs gathers the parts' animators.
void ReadPlacedObjectModel(ModelRecord* self, void* streamArg, PlacedObject* owner)
{
    BufferedStream* stream = (BufferedStream*)streamArg;
    s32 i;
    s32 defaultSkinned;
    s32 headerByte;

    self->nanimators = 0;
    defaultSkinned = ReadBufferedU8(stream);
    headerByte = ReadBufferedU8(stream);
    self->nids = ReadBufferedU8(stream);
    self->links = AllocateZeroedFrontMemory(self->nids * sizeof(ModelLink));
    self->ids = (s32*)AllocateZeroedFrontMemory(self->nids * 4);
    for (s32 n = 0; n < self->nids; n++) {
        self->ids[n] = ReadBufferedS16(stream);
    }
    self->nweights = ReadBufferedU8(stream);
    self->weights = AllocateZeroedFrontMemory(self->nweights * 4);
    ReadBufferedStreamBytes(stream, self->nweights * 4, self->weights);
    self->weightsCopy = CopyToFrontMemory(self->nweights * 4, self->weights);
    self->count = ReadBufferedU16(stream);
    self->parts = (ModelPart*)AllocateZeroedFrontMemory(self->count * sizeof(ModelPart));
    self->poses = (ModelPose*)AllocateZeroedFrontMemory(self->count * sizeof(ModelPose));
    for (i = 0; i < self->count; i++) {
        ModelPart* part = &self->parts[i];
        ModelPose* pose = &self->poses[i];
        s32 j;
        s32 packetIndex;
        s32 flags = ReadBufferedU16(stream);
        if (flags & MODEL_PART_COPIES_PART) {
            s32 sourceIndex = ReadBufferedS16(stream);
            *part = self->parts[sourceIndex];
            *pose = self->poses[sourceIndex];
            part->matrix = AllocateFrontMemory(sizeof(Mat4));
            ReadBufferedMatrix4(stream, part->matrix);
        } else {
            part->outerFadeDistance = MODEL_PART_DEFAULT_OUTER_FADE;
            part->innerFadeDistance = MODEL_PART_DEFAULT_INNER_FADE;
            part->dist = MODEL_FLOAT_MAX;
            part->fogStrength = 1.0f;
            part->radiusScale = 1.0f;
            part->skinned = defaultSkinned;
            pose->f10 = 1.0f;
        }
        s32 copied = flags & MODEL_PART_COPIES_PART;
        s32 hasPoseWord = flags & MODEL_PART_HAS_POSE_WORD;
        s32 hasRadiusScale = flags & MODEL_PART_HAS_RADIUS_SCALE;
        s32 hasSortDist = flags & MODEL_PART_HAS_SORT_DIST;
        s32 hasFogStrength = flags & MODEL_PART_HAS_FOG_STRENGTH;
        s32 hasOuterFade = flags & MODEL_PART_HAS_OUTER_FADE;
        s32 hasInnerFade = flags & MODEL_PART_HAS_INNER_FADE;
        s32 hasAnimator = flags & MODEL_PART_HAS_ANIMATOR;
        s32 hasAngleFade = flags & MODEL_PART_HAS_ANGLE_FADE;
        s32 hasLink = flags & MODEL_PART_HAS_LINK;
        if (hasPoseWord) {
            pose->f0 = ReadBufferedU32(stream);
        }
        if (hasRadiusScale) {
            part->radiusScale = ReadBufferedFloat(stream);
        }
        if (hasSortDist) {
            f32 dist = ReadBufferedFloat(stream);
            if (dist == MODEL_FLOAT_MAX) {
                part->dist = MODEL_FLOAT_MAX;
            } else {
                part->dist = dist * __builtin_fabsf(dist);
            }
        }
        if (hasFogStrength) {
            part->fogStrength = ReadBufferedFloat(stream);
        }
        if (hasOuterFade) {
            part->outerFadeDistance = ReadBufferedFloat(stream);
            if (part->outerFadeDistance == MODEL_FLOAT_MAX) {
                part->outerFadeDistance = MODEL_PART_DEFAULT_OUTER_FADE;
            }
        }
        if (hasInnerFade) {
            part->innerFadeDistance = ReadBufferedFloat(stream);
            if (part->innerFadeDistance == MODEL_FLOAT_MAX) {
                part->innerFadeDistance = MODEL_PART_DEFAULT_INNER_FADE;
            }
        }
        part->innerFadeDistance = part->outerFadeDistance <? part->innerFadeDistance;
        if (hasAnimator) {
            part->animator = ReadAnimator(streamArg);
            self->nanimators++;
        }
        if (hasAngleFade) {
            part->fade = (ModelPartFade*)AllocateFrontMemory(sizeof(ModelPartFade));
            ReadBufferedVector3(stream, &part->fade->axis);
            ReadBufferedVector4(stream, &part->fade->cubic);
        } else {
            part->fade = 0;
        }
        if (hasLink) {
            ModelLink* link = (ModelLink*)AllocateZeroedFrontMemory(sizeof(ModelLink));
            link->owner = owner;
            link->part = part;
            link->id = ReadBufferedS16(stream);
            link->bone = ReadBufferedS8(stream);
            if (link->bone != -1) {
                link->f24 = ReadBufferedFloat(stream);
                link->f28 = ReadBufferedFloat(stream);
                link->f2C = ReadBufferedFloat(stream);
                link->f30 = ReadBufferedFloat(stream);
                ReadBufferedMatrix4(stream, link->matrix);
            }
            link->extraCount = ReadBufferedU8(stream);
            link->secondStream = ReadBufferedU8(stream);
            link->firstStream = ReadBufferedU8(stream);
            part->link = link;
            link->next = self->head;
            self->head = link;
        } else {
            part->link = 0;
        }
        ReadBufferedVector3(stream, part);
        part->radius = ReadBufferedFloat(stream);
        ReadBufferedS16(stream);
        part->cameraFacing = ReadBufferedU8(stream);
        part->kind = ReadBufferedU8(stream);
        part->flags = ReadBufferedU8(stream);
        ComputeCameraFogTerms(g_camera, part->fogTerms, part->fogStrength);
        if (copied) {
            CopyAttachmentPart((AttachmentCopy*)self, part, pose);
        } else {
            packetIndex = 0;
            part->nstrips = ReadBufferedU16(stream);
            part->strips = (ModelStrip*)AllocateZeroedFrontMemory(part->nstrips * sizeof(ModelStrip));
            pose->packets = (StripPackets*)AllocateZeroedFrontMemory(part->nstrips * sizeof(StripPackets));
            for (j = 0; j < part->nstrips; j++) {
                ModelStrip* strip = &part->strips[j];
                StripPackets* stripPackets = &pose->packets[j];
                s32 nvecs;
                s32 nnrms;
                s32 ntints;
                s32 nuvs;
                Vec3* vecs;
                Vec3* nrms;
                u8 (*tints)[4];
                MeshUv* uvs;
                s32 nrefs;
                VertexRefs* refs;
                WeightIndices* ents;
                Vec3* verts;
                Vec3* vnrms;
                StripMesh* mesh;
                f32* weights;
                PushBackMemoryMark();
                ReadBufferedVector3(stream, strip);
                strip->radius = ReadBufferedFloat(stream);
                nvecs = ReadBufferedU8(stream);
                nnrms = ReadBufferedU8(stream);
                ntints = ReadBufferedU8(stream);
                nuvs = ReadBufferedU8(stream);
                nrefs = ReadBufferedU8(stream);
                AlignBufferedStreamPosition(stream, 4);
                vecs = (Vec3*)AllocateBackMemory(nvecs * 12);
                ReadBufferedStreamBytes(stream, nvecs * 12, vecs);
                nrms = (Vec3*)AllocateBackMemory(nnrms * 12);
                ReadBufferedStreamBytes(stream, nnrms * 12, nrms);
                tints = (u8 (*)[4])AllocateBackMemory(ntints * 4);
                ReadBufferedStreamBytes(stream, ntints * 4, tints);
                uvs = (MeshUv*)AllocateBackMemory(nuvs * 8);
                ReadBufferedStreamBytes(stream, nuvs * 8, uvs);
                refs = (VertexRefs*)AllocateBackMemory(nrefs * 4);
                ReadBufferedStreamBytes(stream, nrefs * 4, refs);
                mesh = (StripMesh*)&g_animRecords[ReadBufferedU16(stream)];
                strip->mesh = mesh;
                strip->f14 = ReadBufferedU8(stream);
                strip->nbones = ReadBufferedU8(stream);
                for (s32 n = 0; n < strip->nbones; n++) {
                    strip->bones[n] = ReadBufferedU8(stream);
                }
                s32 size = strip->nbones * nvecs * 4;
                weights = (f32*)AllocateBackMemory(size);
                ReadBufferedStreamBytes(stream, size, weights);
                if (self->nweights != 0) {
                    s32 weight;
                    s32 nverts = ReadBufferedU16(stream);
                    verts = (Vec3*)AllocateBackMemory(nverts * 12);
                    ReadBufferedStreamBytes(stream, nverts * 12, verts);
                    s32 nvnrms = ReadBufferedU16(stream);
                    vnrms = (Vec3*)AllocateBackMemory(nvnrms * 12);
                    ReadBufferedStreamBytes(stream, nvnrms * 12, vnrms);
                    ents = (WeightIndices*)AllocateBackMemory(self->nweights * 8);
                    for (weight = 0; weight < self->nweights; weight++) {
                        ents[weight].pos = (u16*)AllocateBackMemory(nrefs * 2);
                        ReadBufferedStreamBytes(stream, nrefs * 2, ents[weight].pos);
                        ents[weight].nrm = (u16*)AllocateBackMemory(nrefs * 2);
                        ReadBufferedStreamBytes(stream, nrefs * 2, ents[weight].nrm);
                    }
                }
                StripPacket packets[3];
                s32 queued = g_meshQueueCount;
                for (s32 n = 0; n < 3; n++) {
                    AllocateTempPacketBuffer((PacketWriter*)&packets[n], 0x400);
                }
                StripOutputs outs;
                CursorAnimator* anim = part->animator;
                if (anim != 0 && anim->methods->getOutputs != 0) {
                    ((AnimatorBindFn)anim->methods->getOutputs)(anim, outs.p, self, part, strip);
                }
                switch (mesh->kind) {
                case 1:
                case 4:
                case 5:
                case 6:
                case 7:
                case 8:
                case 9:
                case 10:
                    BuildStripMeshPacket((MeshBuildState*)self, part, packetIndex++, strip, mesh,
                                         vecs, nrms, tints, uvs, nrefs, refs, ents, verts, vnrms, weights,
                                         (PacketWriter*)packets, outs.p);
                    break;
                case 0:
                    BuildLitStripMeshPacket((MeshBuildState*)self, part, headerByte, packetIndex++, strip,
                                            mesh, vecs, nrms, tints, uvs, nrefs, refs, ents, verts, vnrms, weights,
                                            (PacketSlot*)packets, outs.p);
                    break;
                }
                u8* starts[3];
                for (s32 n = 0; n < 3; n++) {
                    if (packets[n].cur != packets[n].begin) {
                        DetachPacketBufferCopy((PacketWriter*)&packets[n], &strip->qwc[n], &starts[n], (void**)&strip->addr[n], 0x13);
                        RemapMeshQueueValues(queued, strip->qwc[n] * 16, starts[n], strip->addr[n]);
                        MovedPointer::Fix(outs.p[1], strip->qwc[n] * 16, starts[n], strip->addr[n]);
                        MovedPointer::Fix(outs.p[2], strip->qwc[n] * 16, starts[n], strip->addr[n]);
                        if (strip->extra != 0) {
                            StripExtra* extra = strip->extra;
                            MovedPointer::Fix(&extra->positions, strip->qwc[n] * 16, starts[n], strip->addr[n]);
                            for (s32 slot = 0; slot < part->link->extraCount; slot++) {
                                MovedPointer::Fix(&extra->a4[slot], strip->qwc[n] * 16, starts[n], strip->addr[n]);
                                MovedPointer::Fix(&extra->a14[slot], strip->qwc[n] * 16, starts[n], strip->addr[n]);
                                MovedPointer::Fix(&extra->a24[slot], strip->qwc[n] * 16, starts[n], strip->addr[n]);
                            }
                        }
                    }
                }
                // The strip's unpack pointer moves with its first packet.
                strip->unpack = (StripUnpack*)((u8*)strip->unpack + (s32)(strip->addr[0] - starts[0]));
                BuildPartVifPackets(part, strip, (PartPackets*)stripPackets);
                PopBackMemoryMark();
            }
            part->nmorphs = ReadBufferedU16(stream);
            part->morphs = (ModelMorph*)AllocateZeroedFrontMemory(part->nmorphs * sizeof(ModelMorph));
            for (s32 morphIndex = 0; morphIndex < part->nmorphs; morphIndex++) {
                ModelMorph* morph = &part->morphs[morphIndex];
                s32 n;
                s32 nvecs;
                Vec3* vecs;
                s32 nextra;
                void* extra;
                f32* weights;
                WeightIndices* ents;
                Vec3* verts;
                PushBackMemoryMark();
                nvecs = ReadBufferedU8(stream);
                vecs = (Vec3*)AllocateBackMemory(nvecs * 12);
                ReadBufferedStreamBytes(stream, nvecs * 12, vecs);
                nextra = ReadBufferedU8(stream);
                extra = AllocateBackMemory(nextra * 4);
                ReadBufferedStreamBytes(stream, nextra * 4, extra);
                morph->nbones = ReadBufferedU8(stream);
                for (n = 0; n < morph->nbones; n++) {
                    morph->bones[n] = ReadBufferedU8(stream);
                }
                s32 size = morph->nbones * nvecs * 4;
                weights = (f32*)AllocateBackMemory(size);
                ReadBufferedStreamBytes(stream, size, weights);
                if (self->nweights != 0) {
                    s32 weight;
                    s32 nverts = ReadBufferedU16(stream);
                    verts = (Vec3*)AllocateBackMemory(nverts * 12);
                    ReadBufferedStreamBytes(stream, nverts * 12, verts);
                    ents = (WeightIndices*)AllocateBackMemory(self->nweights * 8);
                    for (weight = 0; weight < self->nweights; weight++) {
                        ents[weight].pos = (u16*)AllocateBackMemory(nvecs * 2);
                        ReadBufferedStreamBytes(stream, nvecs * 2, ents[weight].pos);
                        ents[weight].nrm = 0;
                    }
                }
                ModelPacket packet;
                InitPacketWriter((PacketWriter*)&packet);
                s32 queued = g_meshQueueCount;
                AllocateTempPacketBuffer((PacketWriter*)&packet, self->nweights * 128 + 0x400);
                BuildMorphTargetPacket((MeshBuildState*)self, packetIndex++, morph, nvecs, vecs, nextra, extra, ents, verts, weights, (PacketWriter*)&packet);
                u8* start;
                DetachPacketBufferCopy((PacketWriter*)&packet, &morph->qwc, &start, (void**)&morph->addr, 0x13);
                RemapMeshQueueValues(queued, morph->qwc * 16, start, morph->addr);
                // The unpack pointer moves with the packet.
                morph->unpack = (u16*)((u8*)morph->unpack + (s32)(morph->addr - start));
                PopBackMemoryMark();
            }
        }
    }
    CollectNonNullRefs((RefOwner*)self);
}

// Writes the VIF MSCAL that starts a strip-mesh microprogram for a drawn part: mode 0 starts one
// program, mode 1 another; any other mode writes nothing.
void WriteStripMeshMscal(s32 mode, void* writer)
{
    switch (mode) {
    case 0:
        WriteVifMscal((PacketWriter*)writer, g_flushBatchProgram);
        break;
    case 1:
        WriteVifMscal((PacketWriter*)writer, g_stripMeshMode1Program);
        break;
    }
}

// Writes the VIF MSCAL that starts a morph-target microprogram for a drawn part: mode 0 and mode 1
// start different programs; any other mode writes nothing.
void WriteMorphTargetMscal(s32 mode, void* writer)
{
    switch (mode) {
    case 0:
        WriteVifMscal((PacketWriter*)writer, g_morphTargetMode0Program);
        break;
    case 1:
        WriteVifMscal((PacketWriter*)writer, g_morphTargetMode1Program);
        break;
    }
}

// Builds the packet of a morph target: a header and a GIF tag, then the target's vectors for the
// vertices it moves (through the weight entries), so the microprogram can blend them.
void BuildMorphTargetPacket(MeshBuildState* self, s32 mode, ModelMorph* hdr, s32 n, Vec3* vecs, s32 extra,
                   void* extraData, WeightIndices* ents, Vec3* verts, void* data, PacketWriter* pkt)
{
    PacketWriter f;
    u32 buf[4];
    s32 i;
    Vec3* out;
    s32 off = 0x2B;

    ReserveVifUnpack(pkt, 0xD, 2, 0x16, 0, (u8**)&hdr->unpack);
    FillMemory(hdr->unpack, 0, 0x10);
    InitGifPacket(&f);
    AllocateTempPacketBuffer(&f, 8);
    BeginGifTag(&f, 0, 1, 0xE);
    AddGifRegisterWrite(&f, 0x42, 0x44);
    AddGifRegisterWrite(&f, 1, (u64)g_defaultModelColor.r | ((u64)g_defaultModelColor.g << 8) | ((u64)g_defaultModelColor.b << 16)
                             | ((u64)g_defaultModelColor.a << 24) | (1ULL << 32));
    CloseGifTag(&f, 1);
    CopyWordsToWriter(pkt, 0xC, 2, (u32*)f.begin, 0x18);
    RewindPacketBuffer(&f);
    BeginGifTag(&f, 0xC1, 3, 0x44E);
    AddGifRegisterWrite(&f, 0x47, 0x70000);
    AddGifXyzfEntry(&f, 0, 0, 0, 0);
    AddGifXyzfEntry(&f, 0, 0, 0, 0);
    CloseGifTag(&f, 0);
    BeginGifTag(&f, 1, 3, 0x44E);
    AddGifRegisterWrite(&f, 0x47, 0x72001);
    AddGifXyzfEntry(&f, 0, 0, 0, 0);
    AddGifXyzfEntry(&f, 0, 0, 0, 0);
    CloseGifTag(&f, 1);
    CopyWordsToWriter(pkt, 0xC, 2, (u32*)f.begin, 0x1B);
    // packet record, not an object
    CopyWordsToWriter(pkt, 0xC, 2, (u32*)(f.begin + 0x40), 0x1F);
    CopyWordsToWriter(pkt, 0xC, 2, (u32*)f.begin, 0x23);
    // packet record, not an object
    CopyWordsToWriter(pkt, 0xC, 2, (u32*)(f.begin + 0x40), 0x27);

    hdr->unpack[0] = off;
    off += n;
    hdr->unpack[1] = off;
    CopyWordsToWriter(pkt, 8, n, (u32*)vecs, hdr->unpack[0]);
    if (hdr->nbones > 0)
    {
        hdr->unpack[4] = off;
        off += hdr->nbones * 4;
        hdr->unpack[5] = off;
        QuadClear::Clear(buf);
        off += n;
        WriteVifStrow(pkt, buf);
        WriteVifStmask(pkt, g_morphStmasks[hdr->nbones]);
        CopyWordsToWriter(pkt, g_morphUnpackAddresses[hdr->nbones], n, (u32*)data, hdr->unpack[5]);
        WriteVifStmask(pkt, 0);
    }
    s32 end = off + extra;
    if (self->nweights != 0)
    {
        hdr->unpack[5] = off;
        hdr->unpack[6] = self->nweights + off;
        for (i = 0; i < self->nweights; i++)
        {
            CopyWordsToWriter(pkt, 0, 1, (u32*)&i, 0x1D);
            ReserveVifUnpack(pkt, 8, n, hdr->unpack[6], 0, (u8**)&out);
            u16* idx = ents[i].pos;
            for (s32 k = 0; k < n; k++)
            {
                Vec3* v = &verts[idx[k]];
                out[k].x = v->x - vecs[k].x;
                out[k].y = v->y - vecs[k].y;
                out[k].z = v->z - vecs[k].z;
            }
            WriteVifMscal(pkt, g_morphTargetBlendProgram);
            WriteVifFlushE(pkt);
        }
    }
    hdr->unpack[2] = off;
    hdr->unpack[3] = end;
    CopyWordsToWriter(pkt, 0xE, extra, (u32*)extraData, hdr->unpack[2]);
    WriteMorphTargetMscal(mode, pkt);
    WriteVifMscal(pkt, g_morphTargetTailProgram);
    WriteVifMscal(pkt, g_morphTargetEndProgram);
}

// Builds the VIF packets of an unlit strip mesh (the lit one is BuildLitStripMeshPacket): the
// unpack header, then the vertex positions, colours and UVs, with weights and deltas when skinned,
// per the mesh's kind.
void BuildStripMeshPacket(MeshBuildState* self, ModelPart* part, s32 mode, ModelStrip* hdr, StripMesh* mesh,
                   Vec3* vecs, Vec3* nrms, u8 (*tints)[4], MeshUv* uvs, s32 n, VertexRefs* recs,
                   WeightIndices* ents, Vec3* verts, Vec3* vnrms, f32* weights, PacketWriter* pkt,
                   s32** outs)
{
    u32 buf[4];
    f32* uvOut;
    f32* posOut;
    s32 a;
    u8* b;
    f32* wOut;
    s32 k;
    Vec3* dOut;
    u8* cOut;
    s32 c;
    u8* d;
    s32 off;
    s32 hasUv;
    s32 tinted;
    void* tail;
    void* head;
    AnimCursor* node;
    s32 i;
    VertexRefs* r;

    // A part with attachments gets its own DMA chain, returned from at the end.
    if (part->link != 0) {
        BeginDmaTag(pkt);
    }
    // The header the microprograms read: where each block of the batch starts in VU memory.
    ReserveVifUnpack(pkt, 0xD, 3, 0xB, 0, (u8**)&hdr->unpack);
    off = 0x24;
    FillMemory(hdr->unpack, 0, 0x18);
    hdr->unpack->vertexStride = 3;
    hdr->unpack->off[0] = off;
    off = n * 3 + 0x24;
    hdr->unpack->off[1] = off;
    // The microprograms by kind of mesh, and whether it has UVs and per-vertex tints.
    switch (mesh->kind) {
    case 1:
    case 5:
    case 6:
    case 7:
    case 8:
    case 10:
        head = g_unlitBatchFinishProgram;
        tail = g_unlitBatchProgram;
        tinted = 1;
        hasUv = 1;
        break;
    case 4:
        head = g_unlitKind4BatchFinishProgram;
        tail = g_unlitKind4BatchProgram;
        hasUv = mesh->mode & 2;
        tinted = hasUv;
        break;
    case 9:
        head = g_unlitBatchFinishProgram;
        tail = g_unlitBatchProgram;
        hasUv = 0;
        tinted = 1;
        break;
    }
    cOut = 0;
    uvOut = 0;
    // Each vertex is three quadwords (UV, colour, position), written interleaved.
    WriteVifStcycl(pkt, 1, 3);
    if (hasUv) {
        ReserveVifUnpack(pkt, 8, n, hdr->unpack->off[0], 0, (u8**)&uvOut);
    }
    ReserveVifUnpack(pkt, 0xC, n, hdr->unpack->off[0] + 2, 0, (u8**)&posOut);
    WriteVifStcycl(pkt, 1, 1);
    if (outs[0] != 0) {
        *outs[0] = n;
    }
    if (outs[1] != 0) {
        *outs[1] = (s32)posOut;
    }
    if (outs[2] != 0) {
        *outs[2] = (s32)uvOut;
    }
    if (part->link != 0) {
        StripExtra* e = (StripExtra*)AllocateZeroedFrontMemory(0x34);
        hdr->extra = e;
        e->positions = (s32)posOut;
    }
    // The UVs (0 for none), and the positions with the fog term in w (a vertex with flag bit 7 gets
    // a different base).
    for (i = 0; i < n; i++) {
        r = &recs[i];
        if (hasUv) {
            if (r->uv == 0xFF) {
                uvOut[0] = uvOut[1] = 0.0f;
            } else {
                uvOut[0] = uvs[r->uv].u;
                uvOut[1] = uvs[r->uv].v;
            }
            uvOut[2] = 1.0f;
            uvOut += 3;
        }
        *(Vec3*)posOut = vecs[recs[i].pos];
        if (recs[i].flags >> 7) {
            posOut[3] = part->fogTerms[0] + 32768.0f;
        } else {
            posOut[3] = part->fogTerms[0] + 28672.0f;
        }
        posOut += 4;
    }
    // The mesh's animation cursor, from the part's animator or the mesh's own hook; one that links
    // a node sends it ahead.
    node = 0;
    if (part->animator != 0) {
        node = part->animator->methods->findCursor(part->animator, (const AnimRecord*)mesh);
    }
    if (node == 0 && mesh->hook != 0) {
        node = ((CursorHook*)mesh->hook)->vt[5]((CursorHook*)mesh->hook, mesh);
    }
    WriteStripMeshMscal(mode, pkt);
    if (node != 0 && (node->flags & 2)) {
        ReserveVifUnpack(pkt, 4, 1, 0x16, &a, &b);
        QueueNodeLink(b, a, node);
        WriteVifMscal(pkt, g_nodeLinkProgram);
    }
    // Skinning: each vertex's bone weights.
    if (hdr->nbones > 0) {
        hdr->unpack->off[2] = off;
        off += hdr->nbones * 4;
        hdr->unpack->off[3] = off;
        off += n;
        FillMemory(buf, 0, 0x10);
        WriteVifStrow(pkt, buf);
        WriteVifStmask(pkt, g_stripStmasks[hdr->nbones]);
        ReserveVifUnpack(pkt, g_stripUnpackAddresses[hdr->nbones], n, hdr->unpack->off[3], 0, (u8**)&wOut);
        WriteVifStmask(pkt, 0);
        for (i = 0; i < n; i++) {
            r = &recs[i];
            for (s32 j = 0; j < hdr->nbones; j++) {
                *wOut++ = weights[r->pos * hdr->nbones + j];
            }
        }
        WriteVifMscal(pkt, g_skinWeightProgram);
    }
    // Morph targets: each target's position deltas from the base mesh.
    if (self->nweights != 0) {
        hdr->unpack->off[3] = off;
        off += self->nweights;
        hdr->unpack->strip[3] = off;
        for (k = 0; k < self->nweights; k++) {
            if (k > 0) {
                WriteVifFlushE(pkt);
            }
            CopyWordsToWriter(pkt, 0, 1, (u32*)&k, 0x16);
            ReserveVifUnpack(pkt, 8, n, hdr->unpack->strip[3], 0, (u8**)&dOut);
            u16* idx = ents[k].pos;
            for (i = 0; i < n; i++) {
                r = &recs[i];
                Vec3* v = &verts[idx[i]];
                dOut[i].x = v->x - vecs[r->pos].x;
                dOut[i].y = v->y - vecs[r->pos].y;
                dOut[i].z = v->z - vecs[r->pos].z;
            }
            WriteVifMscal(pkt, g_positionDeltaProgram);
        }
    }
    // The attachment streams of a linked part.
    if (hdr->extra != 0) {
        StripExtra* e = hdr->extra;
        for (s32 i = 0; i < part->link->extraCount; i++) {
            ReserveVifUnpack(pkt, 0xC, n, off, 0, (u8**)&e->a24[i]);
            if (part->link->firstStream != 0) {
                WriteVifUnpack(pkt, 0xC, 4, 0, 0x16, &e->a14[i]);
                WriteVifMscal(pkt, g_extraStreamFirstProgram);
                WriteVifFlushE(pkt);
            }
            if (part->link->secondStream != 0) {
                WriteVifUnpack(pkt, 0xC, 4, 0, 0x16, &e->a4[i]);
                WriteVifMscal(pkt, g_unlitExtraStreamSecondProgram);
                WriteVifFlushE(pkt);
            }
        }
        hdr->unpack->off[3] = off;
        off += n;
    }
    WriteVifMscal(pkt, tail);
    // The colours: the mesh colour halved, or blended with the vertex's tint.
    if (tinted) {
        WriteVifStcycl(pkt, 1, 3);
        ReserveVifUnpack(pkt, 0xE, n, hdr->unpack->off[0] + 1, 0, &cOut);
        WriteVifStcycl(pkt, 1, 1);
        for (i = 0; i < n; i++) {
            s32 j;
            r = &recs[i];
            if ((r->flags & 0x7F) == 0x7F) {
                for (j = 0; j < 4; j++) {
                    cOut[j] = (mesh->color[j] + 1) >> 1;
                }
            } else {
                for (j = 0; j < 4; j++) {
                    cOut[j] = (mesh->color[j] * tints[r->flags & 0x7F][j] + 0x100) / 0x1FE;
                }
            }
            cOut += 4;
        }
    }
    // The strips' index lists, then start the batch.
    for (s32 i = 0; i < mesh->nstrips; i++) {
        FrameSource* s = &mesh->strips[i];
        ReserveVifUnpack(pkt, 0xC, s->stride, off, &c, &d);
        QueueMeshStrip(mesh, s, d, c, n, node);
        hdr->unpack->strip[i] = off;
        off += s->stride;
    }
    WriteVifMscalf(pkt, head);
    if (part->link != 0) {
        CloseDmaTag(pkt);
        AddDmaReturnTag(pkt);
    }
}

// Builds the VIF packets of a lit strip mesh: the unpack header, then the vertex positions,
// normals, colours and UVs of the strip (with the skin weights and their deltas when the mesh is
// skinned or morphs), marking the owner lit.
void BuildLitStripMeshPacket(MeshBuildState* self, ModelPart* part, s32 headerByte, s32 mode, ModelStrip* hdr,
                   StripMesh* mesh, Vec3* vecs, Vec3* nrms, u8 (*tints)[4], MeshUv* uvs,
                   s32 n, VertexRefs* recs, WeightIndices* ents, Vec3* verts, Vec3* vnrms,
                   f32* weights, PacketSlot* pkt, s32** outs)
{
    u32 buf[4];
    f32* posOut;
    f32* wOut;
    s32 k;
    Vec3* dOut;
    QuadLanes* quads;
    f32* nOut;
    u8* cOut;
    Vec3* nDelta;
    f32* uvOut;
    s32 a;
    u8* b;
    s32 c;
    u8* d;
    s32 off;
    AnimCursor* node;
    s32 i;
    VertexRefs* r;

    // A part with attachments gets its own DMA chain, returned from at the end.
    if (part->link != 0) {
        BeginDmaTag((PacketWriter*)&pkt[2]);
    }
    part->lit = 1;
    // The header the microprograms read; a lit vertex is four quadwords, and a skinned part's
    // blocks are aligned to four vertices.
    ReserveVifUnpack((PacketWriter*)&pkt[0], 0xD, 3, 0xB, 0, (u8**)&hdr->unpack);
    off = 0x24;
    FillMemory(hdr->unpack, 0, 0x18);
    hdr->unpack->vertexStride = 4;
    hdr->unpack->f12 = hdr->f14 * 0x7FA6 / 0xFF;
    hdr->unpack->off[0] = off;
    off = n * 4 + 0x24;
    hdr->unpack->off[1] = off;
    if (hdr->nbones != 0 || self->nweights != 0) {
        part->skinned = 1;
    }
    if (part->skinned != 0) {
        off += (((n + 3) & ~3) - n) * 4;
    }
    hdr->unpack->strip[3] = off;
    off += n;
    // Packet 0: the positions with the fog term in w, then the bone weights and the morph targets'
    // position deltas.
    WriteVifStcycl((PacketWriter*)&pkt[0], 1, 4);
    ReserveVifUnpack((PacketWriter*)&pkt[0], 0xC, n, hdr->unpack->off[0] + 3, 0, (u8**)&posOut);
    WriteVifStcycl((PacketWriter*)&pkt[0], 1, 1);
    if (outs[0] != 0) {
        *outs[0] = n;
    }
    if (outs[1] != 0) {
        *outs[1] = (s32)posOut;
    }
    if (part->link != 0) {
        StripExtra* e = (StripExtra*)AllocateZeroedFrontMemory(0x34);
        hdr->extra = e;
        e->positions = (s32)posOut;
    }
    for (i = 0; i < n; i++) {
        r = &recs[i];
        *(Vec3*)posOut = vecs[r->pos];
        if (r->flags >> 7) {
            posOut[3] = part->fogTerms[0] + 32768.0f;
        } else {
            posOut[3] = part->fogTerms[0] + 28672.0f;
        }
        posOut += 4;
    }
    WriteStripMeshMscal(mode, &pkt[0]);
    if (hdr->nbones > 0) {
        hdr->unpack->off[2] = off;
        off += hdr->nbones * 4;
        hdr->unpack->off[3] = off;
        off += n;
        FillMemory(buf, 0, 0x10);
        WriteVifStrow((PacketWriter*)&pkt[0], buf);
        WriteVifStmask((PacketWriter*)&pkt[0], g_litStripStmasks[hdr->nbones]);
        ReserveVifUnpack((PacketWriter*)&pkt[0], g_litStripUnpackAddresses[hdr->nbones], n, hdr->unpack->off[3], 0, (u8**)&wOut);
        WriteVifStmask((PacketWriter*)&pkt[0], 0);
        for (i = 0; i < n; i++) {
            r = &recs[i];
            for (s32 j = 0; j < hdr->nbones; j++) {
                *wOut++ = weights[r->pos * hdr->nbones + j];
            }
        }
        WriteVifMscal((PacketWriter*)&pkt[0], g_skinWeightProgram);
    }
    if (self->nweights != 0) {
        hdr->unpack->off[3] = off;
        off += self->nweights;
        for (k = 0; k < self->nweights; k++) {
            CopyWordsToWriter((PacketWriter*)&pkt[0], 0, 1, (u32*)&k, 0x16);
            ReserveVifUnpack((PacketWriter*)&pkt[0], 8, n, hdr->unpack->strip[3], 0, (u8**)&dOut);
            u16* idx = ents[k].pos;
            for (i = 0; i < n; i++) {
                r = &recs[i];
                Vec3* v = &verts[idx[i]];
                dOut[i].x = v->x - vecs[r->pos].x;
                dOut[i].y = v->y - vecs[r->pos].y;
                dOut[i].z = v->z - vecs[r->pos].z;
            }
            WriteVifMscal((PacketWriter*)&pkt[0], g_positionDeltaProgram);
            WriteVifFlushE((PacketWriter*)&pkt[0]);
        }
    }
    // Packet 1: the normals (in groups of four vertices, one coordinate to a quadword, when skinned
    // without bones or morphs) and the colours, with the morph targets' normal deltas.
    WriteVifStcycl((PacketWriter*)&pkt[1], 1, 4);
    if (part->skinned != 0 && hdr->nbones == 0 && self->nweights == 0) {
        ReserveVifUnpack((PacketWriter*)&pkt[1], 0xC, (n + 3) & ~3, hdr->unpack->off[0], 0, (u8**)&quads);
        nOut = 0;
    } else {
        ReserveVifUnpack((PacketWriter*)&pkt[1], 0xC, n, hdr->unpack->off[0], 0, (u8**)&nOut);
        quads = 0;
    }
    ReserveVifUnpack((PacketWriter*)&pkt[1], 0xE, n, hdr->unpack->off[0] + 1, 0, &cOut);
    WriteVifStcycl((PacketWriter*)&pkt[1], 1, 1);
    if (hdr->nbones > 0) {
        WriteVifMscal((PacketWriter*)&pkt[1], g_litSkinWeightProgram);
    }
    if (self->nweights > 0) {
        for (s32 m = 0; m < self->nweights; m++) {
            if (m > 0) {
                WriteVifFlushE((PacketWriter*)&pkt[1]);
            }
            ReserveVifUnpack((PacketWriter*)&pkt[1], 8, n, hdr->unpack->strip[3], 0, (u8**)&nDelta);
            u16* idx = ents[m].nrm;
            for (i = 0; i < n; i++) {
                r = &recs[i];
                Vec3* v = &vnrms[idx[i]];
                nDelta[i].x = v->x - nrms[r->nrm].x;
                nDelta[i].y = v->y - nrms[r->nrm].y;
                nDelta[i].z = v->z - nrms[r->nrm].z;
            }
            WriteVifMscal((PacketWriter*)&pkt[1], g_normalDeltaProgram);
        }
        WriteVifMscal((PacketWriter*)&pkt[1], g_normalDeltaFinishProgram);
    }
    WriteVifMscal((PacketWriter*)&pkt[1], g_litBatchProgram);
    // The colours as in the unlit mesh; each normal carries the colour's brightness in w.
    for (i = 0; i < n; i++) {
        s32 j;
        r = &recs[i];
        if ((r->flags & 0x7F) == 0x7F) {
            for (j = 0; j < 4; j++) {
                cOut[j] = (mesh->color[j] + 1) >> 1;
            }
        } else {
            for (j = 0; j < 4; j++) {
                cOut[j] = (mesh->color[j] * tints[r->flags & 0x7F][j] + 0x100) / 0x1FE;
            }
        }
        if (nOut != 0) {
            if (r->nrm == 0xFF) {
                nOut[0] = nOut[1] = nOut[2] = 0.0f;
            } else {
                *(Vec3*)nOut = nrms[r->nrm];
            }
            nOut[3] = (cOut[0] + cOut[1] + cOut[2]) * 0.33333334f;
            nOut += 4;
        }
        cOut += 4;
    }
    if (quads != 0) {
        for (i = 0; i < n; i += 4) {
            for (s32 j = 0; j < 4; j++) {
                if (i + j < n) {
                    quads->x[j] = nrms[recs[i + j].nrm].x;
                    quads->y[j] = nrms[recs[i + j].nrm].y;
                    quads->z[j] = nrms[recs[i + j].nrm].z;
                } else {
                    quads->x[j] = quads->y[j] = quads->z[j] = 0.0f;
                }
            }
            FillMemory(quads->w, 0, 0x10);
            quads++;
        }
    }
    // Packet 2: the UVs, the animation cursor's node, the attachment streams and the strips' index
    // lists.
    WriteVifStcycl((PacketWriter*)&pkt[2], 1, 4);
    ReserveVifUnpack((PacketWriter*)&pkt[2], 8, n, hdr->unpack->off[0], 0, (u8**)&uvOut);
    WriteVifStcycl((PacketWriter*)&pkt[2], 1, 1);
    if (outs[2] != 0) {
        *outs[2] = (s32)uvOut;
    }
    for (i = 0; i < n; i++) {
        r = &recs[i];
        if (r->uv == 0xFF) {
            uvOut[0] = uvOut[1] = 0.0f;
        } else {
            uvOut[0] = uvs[r->uv].u;
            uvOut[1] = uvs[r->uv].v;
        }
        uvOut[2] = 1.0f;
        uvOut += 3;
    }
    node = 0;
    if (part->animator != 0) {
        node = part->animator->methods->findCursor(part->animator, (const AnimRecord*)mesh);
    }
    if (node == 0 && mesh->hook != 0) {
        node = ((CursorHook*)mesh->hook)->vt[5]((CursorHook*)mesh->hook, mesh);
    }
    if (node != 0 && (node->flags & 2)) {
        ReserveVifUnpack((PacketWriter*)&pkt[2], 4, 1, 0x16, &a, &b);
        QueueNodeLink(b, a, node);
        WriteVifMscal((PacketWriter*)&pkt[2], g_nodeLinkProgram);
    }
    if (hdr->extra != 0) {
        StripExtra* e = hdr->extra;
        for (s32 i = 0; i < part->link->extraCount; i++) {
            ReserveVifUnpack((PacketWriter*)&pkt[2], 0xC, n, off, 0, (u8**)&e->a24[i]);
            if (part->link->firstStream != 0) {
                WriteVifUnpack((PacketWriter*)&pkt[2], 0xC, 4, 0, 0x16, &e->a14[i]);
                WriteVifMscal((PacketWriter*)&pkt[2], g_extraStreamFirstProgram);
                WriteVifFlushE((PacketWriter*)&pkt[2]);
            }
            if (part->link->secondStream != 0) {
                WriteVifUnpack((PacketWriter*)&pkt[2], 0xC, 4, 0, 0x16, &e->a4[i]);
                WriteVifMscal((PacketWriter*)&pkt[2], g_litExtraStreamSecondProgram);
                WriteVifFlushE((PacketWriter*)&pkt[2]);
            }
        }
        hdr->unpack->off[3] = off;
        off += n;
    }
    WriteVifMscal((PacketWriter*)&pkt[2], g_litBatchThirdProgram);
    s32 slot = 0;
    for (s32 i = 0; i < mesh->nstrips; i++) {
        FrameSource* s = &mesh->strips[i];
        ReserveVifUnpack((PacketWriter*)&pkt[2], 0xC, s->stride, off, &c, &d);
        QueueMeshStrip(mesh, s, d, c, n, node);
        hdr->unpack->strip[slot++] = off;
        off += s->stride;
    }
    if (part->link != 0) {
        CloseDmaTag((PacketWriter*)&pkt[2]);
        AddDmaReturnTag((PacketWriter*)&pkt[2]);
    }
}

// The DMA tags and VIF codes the part drawer writes (the tag id or the command in the word's top
// bits) and where its packets go in VU1 memory.
#define DMA_TAG_CNT 0x10000000       // the data follows the tag
#define DMA_TAG_REFS 0x40000000      // the data is at the tag's address (stalls on the VIF)
#define DMA_TAG_CALL 0x50000000      // the tag's address holds a chain ending in a RET tag
#define VIF_CMD_OFFSET 0x02000000    // OFFSET: the second buffer starts at BASE plus this
#define VIF_CMD_BASE 0x03000000      // BASE: the double buffer's base in VU1 memory
#define VIF_CMD_FLUSHE 0x10000000    // FLUSHE: wait for the microprogram to end
#define VIF_CMD_INTERRUPT 0x80000000 // the code's interrupt bit
#define VIF_CMD_MSCAL 0x14000000     // MSCAL: start the microprogram at the address / 8
#define VIF_CMD_MSCALF 0x15000000    // MSCALF: the same after waiting for the GIF
#define VIF_CMD_UNPACK_V1_32 0x60000000
#define VIF_CMD_UNPACK_V4_32 0x6C000000
#define VIF_UNPACK_UNSIGNED 0x4000
#define VIF_UNPACK_TO_BUFFER 0x8000  // the address is relative to the current buffer (TOPS)
#define VIF_UNPACK_V4_TO_BUFFER (VIF_CMD_UNPACK_V4_32 | VIF_UNPACK_TO_BUFFER | VIF_UNPACK_UNSIGNED)
#define VIF_UNPACK_V1_TO_BUFFER (VIF_CMD_UNPACK_V1_32 | VIF_UNPACK_TO_BUFFER | VIF_UNPACK_UNSIGNED)
#define VU1_DATA_MEMORY 0x1100C000   // VU1's data memory as the EE sees it
// The two VU1 buffers the batches alternate between: their bases sum to VU1_BUFFER_BASE_SUM, so
// the other buffer's base is that minus the current one (g_vu1BufferBase).
#define VU1_BUFFER_FIRST_BASE 0x28
#define VU1_BUFFER_BASE_SUM 0x23C
// Where the morph targets' colour goes in a buffer.
#define PART_MORPH_COLOR_ADDRESS 0x1A
#define VIF_FORMAT_V4_8 0xE          // ReserveVifUnpack's format: four bytes a quadword
#define VIF_CYCLE_EVERY_FOURTH 4     // STCYCL's write length 4: an unpack fills one quadword of four
#define PACKET_MEMORY_TAG 0x1A       // AllocateQuadwordBuffer's kind for these packets [inference]
// Builds the two cached lighting packets of a lit strip (kind 0) of a part that is not skinned,
// which DrawModelPart sends by reference for a cache-lit part (MeshRangeCache has this layout):
// each unpacks one V4-8 colour a vertex (the vertices are 4 quadwords apart, so one write in four)
// and starts a finishing microprogram. The first fills each vertex's quadword 1; the second its
// quadword 2, plus as much again at the strip's second address. The colours are written into the
// packets later through the two unpack cursors.
void BuildPartVifPackets(ModelPart* part, ModelStrip* strip, PartPackets* packets)
{
    PacketWriter writer;
    s32 vertexCount;

    if (strip->mesh->kind != 0) return;
    if (part->skinned != 0) return;
    InitPacketWriter(&writer);
    vertexCount = (strip->unpack->off[1] - strip->unpack->off[0]) / 4;
    AllocateQuadwordBuffer(&writer, (u32)((vertexCount + 7) / 4), PACKET_MEMORY_TAG);
    WriteVifStcycl(&writer, 1, VIF_CYCLE_EVERY_FOURTH);
    ReserveVifUnpack(&writer, VIF_FORMAT_V4_8, vertexCount, strip->unpack->off[0] + 1, 0, (u8**)&packets->firstUnpackCursor);
    WriteVifStcycl(&writer, 1, 1);
    WriteVifMscal(&writer, g_litBatchFinishProgram);
    DetachPacketBuffer(&writer, (u32*)&packets->firstQwc, (u8**)&packets->firstBuffer);
    AllocateQuadwordBuffer(&writer, (u32)((vertexCount + 4) / 2), PACKET_MEMORY_TAG);
    WriteVifStcycl(&writer, 1, VIF_CYCLE_EVERY_FOURTH);
    ReserveVifUnpack(&writer, VIF_FORMAT_V4_8, vertexCount, strip->unpack->off[0] + 2, 0, (u8**)&packets->secondUnpackCursor);
    WriteVifStcycl(&writer, 1, 1);
    ReserveVifUnpack(&writer, VIF_FORMAT_V4_8, vertexCount, strip->unpack->off[1], 0, 0);
    WriteVifMscal(&writer, g_litBatchSecondFinishProgram);
    DetachPacketBuffer(&writer, (u32*)&packets->secondQwc, (u8**)&packets->secondBuffer);
}

// Starts the object's attachments (when the object starts): each part's animator is bound and the
// part's DMA chain is built into its 0x28-byte record, then each link record's oscillator (found
// by the record's id near the object) is attached to the object at the record's part.
void StartAttachments(AttachmentBlock* self, PlacedObject* ctx)
{
    for (s32 i = 0; i < self->partCount; i++) {
        ModelPart* part = self->parts + i;
        CursorAnimator* animator = part->animator;
        if (animator != 0) {
            animator->methods->bind(animator);
        }
        BuildAttachmentDmaChain(self, part, self->chainData + i * 0x28, ctx);
    }
    for (ModelLink* link = self->links; link != 0; link = link->next) {
        void* oscillator = FindFirstObjectById(ctx->world, OBJECT_SEARCH_UNATTACHED | OBJECT_SEARCH_NEAREST, link->id, ctx);
        if (oscillator != 0) {
            AttachNodeToOwner((Oscillator*)oscillator, ctx, (NodeAttachment*)link->part);
        }
    }
}

// Binds each attachment target to the object its key names (found near the owner): the target
// keeps the owner's frame expressed in that object's space, the inverse of the object's frame
// times the owner's.
void BindAttachmentTargets(AttachmentTargets* self, PlacedObject* ctx)
{
    QuadMatrix ownerFrame;
    QuadMatrix targetInverse;
    s32 i;

    for (i = 0; i < self->count; i++) {
        AttachmentTarget* entry = &self->elems[i];
        TargetObject* found = (TargetObject*)FindFirstObjectByIdMode4(ctx->world, self->keys[i], ctx);
        entry->target = found;
        if (found != 0) {
            BuildMatrixFromRotationAndTranslation(&ctx->worldPos, &ctx->worldRot, (Mat4A*)&ownerFrame);
            InvertRigidTransform(&entry->target->worldPos, &entry->target->worldRot, (Quad16*)&targetInverse);
            *(Mat4A*)&entry->m = MultiplyMatrices(*(Mat4A*)&targetInverse, *(Mat4A*)&ownerFrame);
        }
    }
}

// AnimCursor::flags bit 2, set by the level stream: the animator moves the part's own data, so a
// copied object needs its own copy of the part [inference].
#define ANIM_CURSOR_FROM_STREAM 4

// What CopyAttachmentPart copies: a part's strips (their packets and their extra pointers into
// them) and the 0x28-byte record built for the part.
struct PartRecord {
    u8 pad00[0x04];
    u8* packets;            // 0x04: 0x30 bytes an entry
};

// Moves a pointer (held as a word) that points into the block at `from` (`size` bytes) to the same
// place in the block at `to`.
static inline void MovePointerInto(s32* p, u8* from, s32 size, u8* to)
{
    if (p != 0 && !((u8*)*p < from) && (u8*)*p < from + size) {
        // address arithmetic over a variable index
        *p = (s32)((u8*)*p + (to - from));
    }
}

// Copies an object's attachment block from src (when an object is cloned), giving the copy its
// own target, weight and record tables, its own parts when one of them has a stream-driven
// animator or a link record, and its own link records (owned by owner and pointed at the copy's
// parts); then copies each part's own data (CopyAttachmentPart).
void CopyAttachmentBlock(AttachmentCopy* self, PlacedObject* owner, void* src)
{
    s32 i = 0;
    ModelLink** tail;
    CopyMemory(self, src, 0x58); // the whole block (AttachmentCopy names its fields up to 0x54)
    self->animatorCount = 0;
    self->targets = AllocateZeroedFrontMemory(self->targetCount * sizeof(AttachmentTarget));
    self->weights = CopyToFrontMemory(self->weightCount << 2, self->weights);
    self->poses = CopyToFrontMemory(self->count * 0x28, self->poses);
    ModelPart* oldParts = self->parts;
    for (; i < self->count; i++) {
        ModelPart* part = &self->parts[i];
        if ((part->animator && (part->animator->cursor.flags & ANIM_CURSOR_FROM_STREAM)) || part->link) {
            self->parts = (ModelPart*)CopyToFrontMemory(self->count * sizeof(ModelPart), self->parts);
            break;
        }
    }
    // The link records, copied in order into a fresh list.
    tail = &self->head;
    for (ModelLink* source = self->head; source != 0; ) {
        ModelLink* copy = (ModelLink*)CopyToFrontMemory(sizeof(ModelLink), source);
        copy->owner = owner;
        MovePointerInto((s32*)&copy->part, (u8*)oldParts, self->count * sizeof(ModelPart), (u8*)self->parts);
        copy->part->link = copy;
        *tail = copy;
        tail = &copy->next;
        source = copy->next;
    }
    *tail = 0;
    for (i = 0; i < self->count; i++) {
        CopyAttachmentPart(self, &self->parts[i], (u8*)self->poses + i * 0x28);
    }
    CollectNonNullRefs((RefOwner*)self);
}

// Copies an attachment's model part into front memory: its packet table and, when the part is
// animated or linked, its strips, animator and packets, moving the queued mesh strips, node links
// and attachment streams into the copies; then builds each strip's VIF packets. Notes on the form:
// Retail reads part->animator again after the count's store, so the count is its own statement;
// the detached list is walked through a variable of its own (`lw v0; move s0,v0`: the load can't
// pass the store of 0 into the loop's variable); and the strip search reads strip->mesh at each use:
// PRE then loads it once in the loop's entry, after NOTE_INSN_LOOP_BEG, and loop.c calls the loop
// phony and moves nothing out of it (retail reloads the count, the strips and the frame each time).
void CopyAttachmentPart(AttachmentCopy* owner, void* partArg, void* recordArg)
{
    ModelPart* part = (ModelPart*)partArg;
    PartRecord* record = (PartRecord*)recordArg;
    record->packets = (u8*)CopyToFrontMemory(part->nstrips * 0x30, record->packets);
    if (part->animator != 0) {
        owner->animatorCount++;
    }
    s32 animated = part->animator != 0 && (part->animator->cursor.flags & ANIM_CURSOR_FROM_STREAM) != 0;
    s32 linked = part->link != 0;
    s32 queuedBefore;
    // The animator's frame links are queued alreadyRequeued against the copied strips.
    if (animated || linked) {
        queuedBefore = g_meshQueueCount;
        part->strips = (ModelStrip*)CopyToFrontMemory(part->nstrips * sizeof(ModelStrip), part->strips);
        if (part->animator != 0) {
            part->animator = (CursorAnimator*)CopyToFrontMemory(GetAnimatorSize(part->animator->type), part->animator);
            AnimCursor* cursor = &part->animator->cursor;
            FrameLink* links = cursor->links;
            cursor->links = 0;
            for (FrameLink* link = links; link != 0; link = link->next) {
                FrameTarget* target = link->dst;
                if (link->src != 0) {
                    QueueMeshStrip((StripMesh*)cursor->record, link->src, target->dstAddr, target->count, target->flag, cursor);
                } else {
                    QueueNodeLink(target->dstAddr, target->count, cursor);
                }
            }
        }
    }
    for (s32 i = 0; i < part->nstrips; i++) {
        ModelStrip* strip = &part->strips[i];
        u8* packets = record->packets + i * 0x30;
        // Each of the strip's three packets is copied; the strips queued into the old packet are
        // queued alreadyRequeued (once) into the copy, against the mesh strip their source lies in, and the
        // attachment streams' pointers follow.
        if (animated || linked) {
            for (s32 j = 0; j < 3; j++) {
                u8* old = strip->addr[j];
                if (old != 0) {
                    s32 size = strip->qwc[j] << 4;
                    u8* end = old + size;
                    strip->addr[j] = (u8*)CopyToFrontMemory(size, old);
                    for (s32 k = 0; k < queuedBefore; k++) {
                        FrameTarget* queuedOld = &g_meshQueueEntries[k];
                        if (!((u8*)queuedOld->dstAddr < old) && (u8*)queuedOld->dstAddr < end) {
                            s32 alreadyRequeued = 0;
                            for (s32 m = queuedBefore; m < g_meshQueueCount; m++) {
                                FrameTarget* queued = &g_meshQueueEntries[m];
                                if (queued->dstAddr == queuedOld->dstAddr) {
                                    alreadyRequeued = 1;
                                    break;
                                }
                            }
                            if (alreadyRequeued == 0) {
                                FrameSource* source = 0;
                                for (s32 n = 0; n < strip->mesh->nstrips; n++) {
                                    FrameSource* candidate = &strip->mesh->strips[n];
                                    u32 limit = (u32)candidate->base + ((strip->mesh->frameCount * candidate->stride) << 4);
                                    if (!((u32)queuedOld->value < (u32)candidate->base) && (u32)queuedOld->value < limit) {
                                        source = candidate;
                                        break;
                                    }
                                }
                                QueueMeshStrip(strip->mesh, source, queuedOld->dstAddr, queuedOld->count, queuedOld->flag, 0);
                            }
                        }
                    }
                    RemapMeshQueueValues(queuedBefore, size, old, strip->addr[j]);
                    if (linked) {
                        strip->extra = (StripExtra*)CopyToFrontMemory(sizeof(StripExtra), strip->extra);
                        MovePointerInto(&strip->extra->positions, old, strip->qwc[j] << 4, strip->addr[j]);
                        for (s32 k = 0; k < 4; k++) {
                            MovePointerInto(&strip->extra->a4[k], old, strip->qwc[j] << 4, strip->addr[j]);
                            MovePointerInto(&strip->extra->a14[k], old, strip->qwc[j] << 4, strip->addr[j]);
                            MovePointerInto(&strip->extra->a24[k], old, strip->qwc[j] << 4, strip->addr[j]);
                        }
                    }
                }
            }
        }
        BuildPartVifPackets(part, strip, (PartPackets*)packets);
    }
}

// Per-frame update of an object's animators: steps every animator in the object's list that the
// frame claims (its slot 2, with the frame time), then evaluates the oscillator of each step on
// the owner's list from firstStep.
void UpdateAttachments(AnimatorOwner* self, PlacedObject* sub, f32 frameTime)
{
    AnimatorStep* step;
    s32 i;

    for (i = 0; i < sub->elemCount; i++) {
        step = ((AnimatorStep**)sub->elems)[i];
        if (ClaimAnimatorStep((CursorAnimator*)step) != 0) {
            AnimatorStepFn advance = step->vtbl[2];
            if (advance != 0) {
                advance(step, frameTime);
            }
        }
    }
    for (step = self->firstStep; step != 0; step = step->nextStep) {
        EvaluateOscillator((Oscillator*)step->oscillator);
    }
}

// The update method that applies the object's link constraint: when its link record follows an
// object (LINK_FOLLOW) and has a second one, ApplyLinkConstraint is run on the followed object.
void UpdateLinkConstraint(PlacedObject* self)
{
    LinkRecord* link = self->linkRecord;
    if (link && (link->flags & LINK_FOLLOW) && link->second) ApplyLinkConstraint((PlacedObject*)link->followed);
}

// Updates the frames of the object's attachments: from the inverse of the object's own and its
// parent's rigid transform, each attachment gets its matrix in the object's space.
void UpdateAttachmentFrames(PlacedObject* self, ParentFrame* parent)
{
    QuadMatrix toObject;
    QuadMatrix toParent;
    QuadMatrix attachedFrame;
    QuadMatrix inObjectSpace;
    s32 i;
    FramedAttachmentList* list = (FramedAttachmentList*)self->model;

    if (list->count > 0) {
        InvertRigidTransform(&self->worldPos, &self->worldRot, (Quad16*)&toObject);
        if (parent != 0) {
            InvertRigidTransform(&parent->pos, &parent->rot, (Quad16*)&toParent);
        } else {
            toParent = toObject;
        }
        // Each attachment's matrix in the object's space: from its own drawn matrix relative to the
        // parent when it has one, else from its world placement.
        for (i = 0; i < list->count; i++) {
            FramedAttachment* entry = &list->items[i];
            if (entry->obj != 0) {
                entry->obj->vt->f(entry->obj);
                LinkRecord* link = entry->obj->link;
                if (link != 0 && (link->flags & LINK_OWN_DRAW_QUADS) && link->hasDrawQuads != 0) {
                    attachedFrame = *(QuadMatrix*)link->quads;
                    *(Mat4A*)&inObjectSpace = MultiplyMatrices(*(Mat4A*)&toParent, *(Mat4A*)&attachedFrame);
                } else {
                    BuildMatrixFromRotationAndTranslation((const Vec4*)entry->obj->worldPos, (const Mat3*)entry->obj->worldRot, (Mat4A*)&attachedFrame);
                    *(Mat4A*)&inObjectSpace = MultiplyMatrices(*(Mat4A*)&toObject, *(Mat4A*)&attachedFrame);
                }
                *(Mat4A*)&entry->ownerSpaceMatrix = MultiplyMatrices(*(Mat4A*)&inObjectSpace, *(Mat4A*)&entry->offsetMatrix);
            }
        }
    }
}

// The GS's RGBAQ register value of a colour, with Q 1.0.
static inline u64 PackRgbaq(u8 a, u8 r, u8 g, u8 b)
{
    return (u64)r | ((u64)g << 8) | ((u64)b << 16) | ((u64)a << 24) | (1ULL << 32);
}
struct ModelDmaQuadword { u64 data; u64 address; };
// A strip's cached lighting packets (BuildPartVifPackets; DrawModelPart's MeshRangeCache).
struct DmaPacketRow { s32 firstQwc; u8* firstBuffer; s32 firstUnpackCursor; s32 secondQwc; u8* secondBuffer; u8 pad14[0x30 - 0x14]; };
// A part's 0x28-byte record (DrawModelPart's PartLightCache): its strips' packet rows, and the two
// prebuilt chains, one for each VU1 buffer the part's first batch can start in.
struct AttachmentDmaResult { u8 pad0[4]; DmaPacketRow* packets; u8 pad8[0x18 - 8]; s32 qwc[2]; u8* addr[2]; };

// Builds (when the object starts) the prebuilt DMA chains DrawModelPart calls for a part drawn
// unlit or with cached lights: only for a part with no skinning, no morph weights and no bones.
// For each of the two VU1 buffers the part's first batch can start in, a chain sends each strip's
// packets (called when the part is linked) and each morph target with the default colour, every
// batch after the first in the other buffer; a part of one batch uses the first chain for both.
void BuildAttachmentDmaChain(void* modelArg, void* partArg, void* recordArg, void* ctx)
{
    AttachmentCopy* model = (AttachmentCopy*)modelArg;
    ModelPart* part = (ModelPart*)partArg;
    AttachmentDmaResult* record = (AttachmentDmaResult*)recordArg;
    PacketWriter writer;
    ModelDmaQuadword colorWrite;
    s32 pass;
    s32 i, k;
    s32 batchCount;
    s32 bufferBase;

    InitPacketWriter(&writer);
    if (part->skinned) return;
    if (!record) return;
    if (model->weightCount) return;
    for (i = 0; i < part->nstrips; i++) {
        if (part->strips[i].nbones) return;
    }
    for (k = 0; k < part->nmorphs; k++) {
        if (part->morphs[k].nbones) return;
    }
    for (pass = 0; pass < 2; pass++) {
        s32 baseSum = VU1_BUFFER_BASE_SUM;
        // The base before the first batch: the first batch flips it to 0x28 in pass 0 and to the
        // other buffer in pass 1.
        bufferBase = VU1_BUFFER_BASE_SUM - VU1_BUFFER_FIRST_BASE;
        PushBackMemoryMark();
        AllocateTempPacketBuffer(&writer, 0x1000);
        batchCount = 0;
        if (pass == 0) bufferBase = VU1_BUFFER_FIRST_BASE;
        for (i = 0; i < part->nstrips; i++) {
            ModelStrip* strip = &part->strips[i];
            DmaPacketRow* row = &record->packets[i];
            bufferBase = baseSum - bufferBase;
            if (batchCount++ > 0) {
                BeginDmaTag(&writer);
                WriteVifBaseOffset(&writer, bufferBase, 0);
                CloseDmaTag(&writer);
            }
            switch (strip->mesh->kind) {
            case 0:
                AddDmaRefTag(&writer, strip->qwc[0], strip->addr[0]);
                if (part->link) {
                    AddDmaCallTag(&writer, strip->addr[2]);
                } else {
                    AddDmaRefTag(&writer, strip->qwc[2], strip->addr[2]);
                }
                AddDmaRefTag(&writer, row->firstQwc, row->firstBuffer);
                AddDmaRefTag(&writer, row->secondQwc, row->secondBuffer);
                break;
            case 1:
            case 4: case 5: case 6: case 7: case 8: case 9: case 10:
                if (part->link) {
                    AddDmaCallTag(&writer, strip->addr[0]);
                } else {
                    AddDmaRefTag(&writer, strip->qwc[0], strip->addr[0]);
                }
                break;
            }
        }
        for (k = 0; k < part->nmorphs; k++) {
            ModelMorph* morph = &part->morphs[k];
            bufferBase = baseSum - bufferBase;
            BeginDmaTag(&writer);
            if (batchCount++ > 0) WriteVifBaseOffset(&writer, bufferBase, 0);
            colorWrite.address = 1;
            colorWrite.data = PackRgbaq(g_defaultModelColor.a, g_defaultModelColor.r, g_defaultModelColor.g, g_defaultModelColor.b);
            CopyWordsToWriter(&writer, 0xC, 1, (u32*)&colorWrite, PART_MORPH_COLOR_ADDRESS);
            CloseDmaTag(&writer);
            AddDmaRefTag(&writer, morph->qwc, morph->addr);
        }
        AddDmaReturnTag(&writer);
        DetachPacketBufferCopy(&writer, &record->qwc[pass], 0, (void**)&record->addr[pass], 0x19);
        PopBackMemoryMark();
        if (batchCount < 2) {
            record->qwc[1] = record->qwc[0];
            record->addr[1] = record->addr[0];
            return;
        }
    }
}

// Switches to the other VU1 buffer and writes its BASE and OFFSET into the frame's VIF packet
// (for a batch drawn outside DrawModelPart, keeping its alternation [inference]).
void FlipVifBaseOffset(void)
{
    s32 base = VU1_BUFFER_BASE_SUM - g_vu1BufferBase;
    g_vu1BufferBase = base;
    WriteVifBaseOffset(&g_vifPacketWriter, base, 0);
}

// The part drawer DrawPlacedObjectParts runs for each 0x70-byte part of a placed object (ModelPart): it
// writes the part's header block, its bone matrices and weights and the DMA references of its
// strips and morph targets.
struct ModelBone { u8 pad0[0x50]; Mat4 m; };
struct PartSkin {
    u8 pad0[4];
    ModelBone* bones;     // 0x04
    u8 pad8[0x38 - 0x8];
    u32 flags;              // 0x38
    u8 r, g, b, a;          // 0x3C
    s32 count;              // 0x40
    s32* words;             // 0x44
};
struct MeshRangeCache {
    s32 firstQwc;           // 0x00: a cached packet DrawModelPart sends by reference (its size in
    u8* firstPacket;        // 0x04  quadwords and address) when the lights did not change (mode 0)
    u8 pad08[4];
    s32 secondQwc;          // 0x0C: and one it sends then and when only some changed (mode 1)
    u8* secondPacket;       // 0x10
    u8 pad14[4];
    f32 lastTime;           // 0x18
    s32 count;              // 0x1C
    void* nodes[4];         // 0x20
};
struct PartLightCache {
    u8 pad0[4];
    MeshRangeCache* items;  // 0x04
    s32 lightFrame;         // 0x08
    s32 lightCount;         // 0x0C
    u8 pad10[0x18 - 0x10];
    s32 f18;                // 0x18
    u8 pad1C[0x20 - 0x1C];
    void* refs[2];          // 0x20
};
struct PartOwnerClass { u8 pad0[8]; u32 flags; };
struct PartOwner { PartOwnerClass* cls; u8 pad4[0x410 - 4]; s32 f410; };
struct PartDrawRequest {
    u8 pad0[0x10];
    Mat4A m;                // 0x10
    f32 scale;              // 0x50: uploaded as the header's scale [inference]
    f32 alpha;              // 0x54
    u8 pad58[8];
    Quad16 center;          // 0x60
    PartOwner* owner;       // 0x70
    PartSkin* skin;         // 0x74
    ModelPart* part;        // 0x78
    PartLightCache* cache;  // 0x7C
};
struct PartHeaderBatch {
    Mat4A m;                // 0x00
    Mat4A inverse;          // 0x40: m's rigid inverse
    QuadP fog;              // 0x80
    f32 scale;              // 0x90: the request's scale, at VertexBatch::scale's place in the same
                            // header [inference]
    s32 mode;               // 0x94
    s32 f98;                // 0x98
    s32 lightCount;         // 0x9C
    union {
        Quad16 center;      // 0xA0
        struct { f32 pad[3]; f32 fAC; } w;
    };
};
// The header batch's size in quadwords (PartHeaderBatch).
#define PART_HEADER_QWORDS 0xB

struct ModelVifQuadword { u64 lo; u64 hi; };
struct VifPacketWriter {
    // Opens a CNT tag whose count Close fills in.
    static u32* Open(PacketWriter* w)
    {
        u32* tag = (u32*)w->cur;
        *(u64*)w->cur = DMA_TAG_CNT;
        w->cur += 16;
        return tag;
    }
    // A CNT tag of one quadword (its four VIF codes follow).
    static void Cnt1(PacketWriter* w)
    {
        *(u64*)w->cur = DMA_TAG_CNT | 1;
        w->cur += 16;
    }
    static void Word(PacketWriter* w, u32 v)
    {
        *(u32*)w->cur = v;
        w->cur += 4;
    }
    static void Copy(PacketWriter* w, void* src, s32 size)
    {
        WordCopy::Words(w->cur, src, size >> 2);
        w->cur += size;
    }
    // Pads the packet with NOPs to a quadword.
    static void Pad(PacketWriter* w)
    {
        while (w->curU & 0xF) {
            *(u32*)w->cur = 0;
            w->cur += 4;
        }
    }
    static void Close(PacketWriter* w, u32* tag)
    {
        *tag |= ((w->cur - (u8*)tag) >> 4) - 1;
    }
    static void Refs(PacketWriter* w, s32 qwc, void* addr)
    {
        *(u64*)w->cur = (s64)(qwc | DMA_TAG_REFS) | ((s64)addr << 32);
        w->cur += 16;
    }
    static void Call(PacketWriter* w, void* addr)
    {
        *(u64*)w->cur = ((s64)addr << 32) | DMA_TAG_CALL;
        w->cur += 16;
    }
    // A quadword of its own that starts a microprogram (mscal is VIF_CMD_MSCAL or _MSCALF),
    // followed by the code `then` and two NOPs.
    static void StartMicroprogram(PacketWriter* w, u32 mscal, u8* program, u32 then)
    {
        Cnt1(w);
        Word(w, ((u32)program >> 3) | mscal);
        Word(w, then);
        Word(w, 0);
        Word(w, 0);
    }
    // A V4-32 unpack of num quadwords to addr (flags 0xC000): the command word is formed at its
    // store from the literal, so loop.c leaves the constant in the strip loop as retail does
    // (passed in as a parameter it lives from the inline's entry and is hoisted).
    static void UnpackV4(PacketWriter* w, void* src, s32 num, u32 addr)
    {
        *(u32*)w->cur = (num << 16) | addr | VIF_UNPACK_V4_TO_BUFFER;
        w->cur += 4;
        Copy(w, src, num << 4);
    }
    // An unpack of size bytes with its command word and address: the source first, so its
    // address is expanded before the command (the bone loops' preheaders, in retail's order).
    static void UnpackAt(PacketWriter* w, void* src, s32 size, u32 cmd, u32 addr)
    {
        Word(w, cmd | addr);
        Copy(w, src, size);
    }
};
// The alpha a model is drawn with: up to 0x40 as it is, 0x41 to 0x7F as 0x40, and 0x80 or more as
// 0x80.
static inline u8 LimitModelAlpha(u8 a)
{
    if (a <= 0x40) {
        return a;
    }
    if ((s8)a >= 0) {
        return 0x40;
    }
    return 0x80;
}
// Draw callback of one model part (queued by QueuePlacedObjectModelParts): builds the DMA/VIF
// packets that draw the part's strips and morph targets. Parts, in order:
//  1. Header batch: the part's matrix and its inverse, fog and the sphere centre.
//  2. Lighting mode header.mode, from the part's flags and its light cache: -1 unlit; 4 the part
//     has its own light, or is skinned (lights collected for the sphere); 2 no cache, collect
//     fresh; 0 cache still valid and no dynamic light reaches the part (reuse the cached count);
//     1 cache valid plus dynamic lights; 3 cache stale, recollect and stamp it with the frame
//     (2 when only dynamic lights were found). The collected lights are in lights[], the static
//     ones first.
//  3. Range records (collected when part->flags & 3 and the object has no per-strip cache): the
//     records in reach of the sphere are queued after each strip that passes the sphere test.
//  4. Fast path: with a cache holding a prebuilt call (cache->f18), unlit or cache-lit, an
//     unskinned part sends only the header and calls the cached packet built for the current VU1
//     buffer; it leaves g_vu1BufferBase on the buffer the part's last batch used. It is skipped
//     when any strip's cache was used this game tick (goes to the slow path).
//  5. Strips: each opens a packet with its bone matrices and skin words, then by its mesh's kind
//     sends the strip's packets and, for kind 0, the lights per mode (refs to each light's data
//     and microprogram starts with the lit-batch programs); kinds 1, 6-10 send the data only;
//     kinds 4 and 5 are sent and then skip the range records.
//  6. Morph targets (skipped when the skin hides the part or the alpha is <= 0): each opens a
//     packet with its bones and skin, the colour (the skin's, or the default colour
//     g_defaultModelColor) scaled by the request's alpha, and refs the target's packet.
// Packet data is either called (shared in front memory when part->link) or sent by reference.
void DrawModelPart(PartDrawRequest* self)
{
    PartHeaderBatch header;
    void* lights[128];
    void* rangeRecords[16];
    ModelVifQuadword quad; // the strip's centre in view space, then the morph targets' colour
    s32 staticLightCount;
    s32 lightCount;
    s32 rangeRecordCount;
    ModelPart* part = self->part;
    PartOwner* owner = self->owner;
    PartLightCache* cache = self->cache;
    PartSkin* skin = self->skin;
    s32 useCache;
    s32 batchCount;
    s32 i;
    s32 morphIndex;
    u32* tag;
    ModelStrip* strip;
    MeshRangeCache* stripCache;
    f32 stripRadius;

    // 1. The header batch.
    header.m = self->m;
    InvertRigidTransform(&self->m.m[3], &self->m, (Quad16*)&header.inverse);
    header.fog = part->fog;
    staticLightCount = 0;
    lightCount = 0;
    // 2. The lighting mode and the lights.
    if (part->lit != 0) {
        if (part->sparkle != 0) {
            lightCount = 1;
            staticLightCount = 1;
            lights[0] = part->sparkle->sprite;
            header.center = self->center;
            header.mode = 4;
            header.lightCount = 2;
        } else if (part->skinned != 0) {
            header.lightCount = CollectLightsForSphere(g_currentWorld, (const Vec4*)&self->center, part->radius, 1, 0x80, &staticLightCount, &lightCount, (LightObject**)lights);
            header.center = self->center;
            header.mode = 4;
        } else if (cache == 0) {
            header.lightCount = CollectLightsForSphere(g_currentWorld, (const Vec4*)&self->center, part->radius, 3, 0x80, &staticLightCount, &lightCount, (LightObject**)lights);
            header.mode = 2;
        } else if (cache->lightFrame >= g_lightingChangeFrame) {
            if (g_lightCount != 0) {
                header.lightCount = CollectLightsForSphere(g_currentWorld, (const Vec4*)&self->center, part->radius, 2, 0x80, 0, &lightCount, (LightObject**)lights);
            }
            if (lightCount != 0) {
                header.mode = 1;
                if (header.lightCount < cache->lightCount) {
                    header.lightCount = cache->lightCount;
                }
            } else {
                header.mode = 0;
                header.lightCount = cache->lightCount;
            }
        } else {
            header.lightCount = CollectLightsForSphere(g_currentWorld, (const Vec4*)&self->center, part->radius, 7, 0x80, &staticLightCount, &lightCount, (LightObject**)lights);
            if (staticLightCount == 0 && lightCount > 0) {
                header.mode = 2;
            } else {
                header.mode = 3;
                cache->lightFrame = g_frameCount;
            }
            cache->lightCount = header.lightCount;
        }
    } else {
        header.mode = -1;
        header.lightCount = 2;
    }

    // 3. The range records in reach, unless the object caches them per strip.
    useCache = cache != 0 && (owner->cls->flags & 2) && owner->f410 != 0;
    rangeRecordCount = 0;
    if (!useCache && (part->flags & 3)) {
        CollectRangeRecordsInReach(g_currentWorld, &self->center, 0x10, &rangeRecordCount, (RangeRecord**)rangeRecords, part->radius);
    }
    header.scale = self->scale;
    header.f98 = 1;
    if (part->flags & 4) {
        header.w.fAC = 1.0f;
    } else {
        header.w.fAC = g_currentWorld->value;
    }
    batchCount = 0;

    // 4. The fast path: the header, then a call of the cached packet built for this VU1 buffer.
    if (cache != 0 && cache->f18 != 0 && (header.mode == -1 || header.mode == 0)
        && (useCache || rangeRecordCount == 0) && !(skin->flags & 3)) {
        if (useCache) {
            for (i = 0; i < part->nstrips; i++) {
                MeshRangeCache* earlier = &cache->items[i];
                if (earlier->count != 0 && earlier->lastTime == g_gameClock.time) {
                    goto slow;
                }
            }
        }
        {
            s32 inSecondBuffer = g_vu1BufferBase != VU1_BUFFER_FIRST_BASE;
            g_vu1BufferBase = VU1_BUFFER_BASE_SUM - g_vu1BufferBase;
            tag = VifPacketWriter::Open(&g_vifPacketWriter);
            VifPacketWriter::Word(&g_vifPacketWriter, g_vu1BufferBase | VIF_CMD_BASE);
            VifPacketWriter::Word(&g_vifPacketWriter, VIF_CMD_OFFSET);
            VifPacketWriter::UnpackV4(&g_vifPacketWriter, &header, PART_HEADER_QWORDS, 0);
            VifPacketWriter::Pad(&g_vifPacketWriter);
            VifPacketWriter::Close(&g_vifPacketWriter, tag);
            VifPacketWriter::Call(&g_vifPacketWriter, cache->refs[inSecondBuffer]);
            // Each batch flipped the buffer: an even count ends back where it started.
            if ((part->nstrips + part->nmorphs) & 1) {
                return;
            }
            g_vu1BufferBase = VU1_BUFFER_BASE_SUM - g_vu1BufferBase;
            return;
        }
    }
slow:
    // 5. The strips, each in the other VU1 buffer from the last.
    for (i = 0; i < part->nstrips; i++) {
        s32 k;
        s32 j;
        s32 skinWordCount;
        strip = &part->strips[i];
        if (cache != 0) {
            stripCache = &cache->items[i];
        } else {
            stripCache = 0;
        }
        g_vu1BufferBase = VU1_BUFFER_BASE_SUM - g_vu1BufferBase;
        tag = VifPacketWriter::Open(&g_vifPacketWriter);
        batchCount++;
        VifPacketWriter::Word(&g_vifPacketWriter, g_vu1BufferBase | VIF_CMD_BASE);
        VifPacketWriter::Word(&g_vifPacketWriter, VIF_CMD_OFFSET);
        if (batchCount == 1) {
            VifPacketWriter::UnpackV4(&g_vifPacketWriter, &header, PART_HEADER_QWORDS, 0);
        }
        if (strip->nbones > 0) {
            u32 addr = strip->unpack->off[2];
            for (k = 0; k < strip->nbones; k++) {
                VifPacketWriter::UnpackAt(&g_vifPacketWriter, &skin->bones[strip->bones[k]].m, sizeof(Mat4), VIF_UNPACK_V4_TO_BUFFER | (4 << 16), addr);
                addr += 4;
            }
        }
        skinWordCount = skin->count;
        if (skinWordCount > 0) {
            VifPacketWriter::UnpackAt(&g_vifPacketWriter, skin->words, skinWordCount << 2, (skinWordCount << 16) | VIF_UNPACK_V1_TO_BUFFER, strip->unpack->off[3]);
        }
        VifPacketWriter::Pad(&g_vifPacketWriter);
        VifPacketWriter::Close(&g_vifPacketWriter, tag);

        // The strip's packets by its mesh's kind; a lit strip (kind 0) adds its lights by mode.
        switch (strip->mesh->kind) {
        case 0:
            VifPacketWriter::Refs(&g_vifPacketWriter, strip->qwc[0], strip->addr[0]);
            switch (header.mode) {
            // Cached lights only: the cached light packets.
            case 0:
                if (part->link) {
                    VifPacketWriter::Call(&g_vifPacketWriter, strip->addr[2]);
                } else {
                    VifPacketWriter::Refs(&g_vifPacketWriter, strip->qwc[2], strip->addr[2]);
                }
                VifPacketWriter::Refs(&g_vifPacketWriter, stripCache->firstQwc, stripCache->firstPacket);
                VifPacketWriter::Refs(&g_vifPacketWriter, stripCache->secondQwc, stripCache->secondPacket);
                break;
            // Cached lights plus dynamic ones: the dynamic lights' packets after the cached second
            // packet.
            case 1:
                VifPacketWriter::Refs(&g_vifPacketWriter, stripCache->secondQwc, stripCache->secondPacket);
                VifPacketWriter::Refs(&g_vifPacketWriter, strip->qwc[1], strip->addr[1]);
                for (k = 0; k < lightCount; k++) {
                    ConeVolume* light = (ConeVolume*)lights[k];
                    VifPacketWriter::Refs(&g_vifPacketWriter, light->packetSize, light->packet);
                }
                VifPacketWriter::StartMicroprogram(&g_vifPacketWriter, VIF_CMD_MSCAL, g_litBatchSecondProgram, VIF_CMD_FLUSHE);
                if (part->link) {
                    VifPacketWriter::Call(&g_vifPacketWriter, strip->addr[2]);
                } else {
                    VifPacketWriter::Refs(&g_vifPacketWriter, strip->qwc[2], strip->addr[2]);
                }
                VifPacketWriter::StartMicroprogram(&g_vifPacketWriter, VIF_CMD_MSCAL, g_litBatchFinishProgram, VIF_CMD_FLUSHE);
                break;
            // Fresh lights (or the part's own): every light's packet.
            case 2:
            case 4:
                VifPacketWriter::Refs(&g_vifPacketWriter, strip->qwc[1], strip->addr[1]);
                for (k = 0; k < lightCount; k++) {
                    ConeVolume* light = (ConeVolume*)lights[k];
                    VifPacketWriter::Refs(&g_vifPacketWriter, light->packetSize, light->packet);
                }
                VifPacketWriter::StartMicroprogram(&g_vifPacketWriter, VIF_CMD_MSCAL, g_litBatchSecondProgram, VIF_CMD_FLUSHE);
                if (part->link) {
                    VifPacketWriter::Call(&g_vifPacketWriter, strip->addr[2]);
                } else {
                    VifPacketWriter::Refs(&g_vifPacketWriter, strip->qwc[2], strip->addr[2]);
                }
                VifPacketWriter::StartMicroprogram(&g_vifPacketWriter, VIF_CMD_MSCALF, g_litBatchFinishProgram, 0);
                break;
            // Recollected: the static lights, then (the FLUSHE raising an interrupt) a record of
            // where this batch's lit results sit in VU1 memory, for building the strip's cache
            // [inference], then all the lights.
            case 3: {
                VifPacketWriter::Refs(&g_vifPacketWriter, strip->qwc[1], strip->addr[1]);
                for (k = 0; k < staticLightCount; k++) {
                    ConeVolume* light = (ConeVolume*)lights[k];
                    VifPacketWriter::Refs(&g_vifPacketWriter, light->packetSize, light->packet);
                }
                VifPacketWriter::StartMicroprogram(&g_vifPacketWriter, VIF_CMD_MSCAL, g_litBatchSecondProgram, VIF_CMD_FLUSHE | VIF_CMD_INTERRUPT);
                {
                    s32 base = g_vu1BufferBase;
                    u32* record = (u32*)g_buildFrameData++;
                    record[0] = ((base + strip->unpack->off[0]) << 4) + VU1_DATA_MEMORY;
                    record[1] = ((base + strip->unpack->off[1]) << 4) + VU1_DATA_MEMORY;
                    record[2] = ((base + strip->unpack->strip[3]) << 4) + VU1_DATA_MEMORY;
                    record[3] = (u32)stripCache;
                }
                if (k < lightCount) {
                    VifPacketWriter::Refs(&g_vifPacketWriter, strip->qwc[1], strip->addr[1]);
                    for (k = 0; k < lightCount; k++) {
                        ConeVolume* light = (ConeVolume*)lights[k];
                        VifPacketWriter::Refs(&g_vifPacketWriter, light->packetSize, light->packet);
                    }
                    VifPacketWriter::StartMicroprogram(&g_vifPacketWriter, VIF_CMD_MSCAL, g_litBatchSecondProgram, 0);
                }
                if (part->link) {
                    VifPacketWriter::Call(&g_vifPacketWriter, strip->addr[2]);
                } else {
                    VifPacketWriter::Refs(&g_vifPacketWriter, strip->qwc[2], strip->addr[2]);
                }
                VifPacketWriter::StartMicroprogram(&g_vifPacketWriter, VIF_CMD_MSCALF, g_litBatchFinishProgram, 0);
                break;
            }
            }
            break;
        case 1:
        case 6:
        case 7:
        case 8:
        case 9:
        case 10:
            if (part->link) {
                VifPacketWriter::Call(&g_vifPacketWriter, strip->addr[0]);
            } else {
                VifPacketWriter::Refs(&g_vifPacketWriter, strip->qwc[0], strip->addr[0]);
            }
            break;
        case 4:
            if (part->link) {
                VifPacketWriter::Call(&g_vifPacketWriter, strip->addr[0]);
            } else {
                VifPacketWriter::Refs(&g_vifPacketWriter, strip->qwc[0], strip->addr[0]);
            }
            continue;
        case 5:
            if (part->link) {
                VifPacketWriter::Call(&g_vifPacketWriter, strip->addr[0]);
            } else {
                VifPacketWriter::Refs(&g_vifPacketWriter, strip->qwc[0], strip->addr[0]);
            }
            continue;
        default:
            continue;
        }

        // The range records that reach the strip's sphere are queued after it.
        if (useCache) {
            if (stripCache->lastTime == g_gameTime) {
                rangeRecordCount = stripCache->count;
            } else {
                rangeRecordCount = 0;
            }
        }
        if (rangeRecordCount != 0) {
            TransformByMatrixWithW((const Quad16*)&header, &strip->pos, 1.0f, (Vec4*)&quad);
            stripRadius = strip->radius * part->radiusScale;
        }
        for (j = 0; j < rangeRecordCount; j++) {
            void* record;
            if (useCache) {
                record = stripCache->nodes[j];
            } else {
                record = rangeRecords[j];
                if (RangeRecordMatchesKinds((RangeRecord*)record, part->flags) == 0) {
                    continue;
                }
            }
            if (RangeRecordReachesSphere((RangeRecord*)record, &quad, stripRadius) != 0) {
                QueueRangeRecordPacket((RangeRecord*)record);
            }
        }
    }

    // 6. The morph targets, unless hidden: each with its bones, skin words and its colour scaled by
    // the alpha.
    if (skin != 0 && (skin->flags & 1)) {
        return;
    }
    if (self->alpha <= 0.0f) {
        return;
    }
    for (morphIndex = 0; morphIndex < part->nmorphs; morphIndex++) {
        ModelMorph* morph = &part->morphs[morphIndex];
        s32 skinWordCount;
        if (skin != 0 && (skin->flags & 2)) {
            u8 alpha = LimitModelAlpha((s32)(skin->a * self->alpha));
            quad.hi = 1;
            quad.lo = PackRgbaq(alpha, skin->r, skin->g, skin->b);
        } else {
            quad.lo = PackRgbaq(LimitModelAlpha((s32)(g_defaultModelColor.a * self->alpha)), g_defaultModelColor.r, g_defaultModelColor.g, g_defaultModelColor.b);
            quad.hi = 1;
        }
        g_vu1BufferBase = VU1_BUFFER_BASE_SUM - g_vu1BufferBase;
        tag = VifPacketWriter::Open(&g_vifPacketWriter);
        batchCount++;
        VifPacketWriter::Word(&g_vifPacketWriter, g_vu1BufferBase | VIF_CMD_BASE);
        VifPacketWriter::Word(&g_vifPacketWriter, VIF_CMD_OFFSET);
        if (batchCount == 1) {
            VifPacketWriter::UnpackV4(&g_vifPacketWriter, &header, PART_HEADER_QWORDS, 0);
        }
        if (morph->nbones > 0) {
            u32 addr = morph->unpack[4];
            s32 k;
            for (k = 0; k < morph->nbones; k++) {
                VifPacketWriter::UnpackAt(&g_vifPacketWriter, &skin->bones[morph->bones[k]].m, sizeof(Mat4), VIF_UNPACK_V4_TO_BUFFER | (4 << 16), addr);
                addr += 4;
            }
        }
        skinWordCount = skin->count;
        if (skinWordCount > 0) {
            VifPacketWriter::UnpackAt(&g_vifPacketWriter, skin->words, skinWordCount << 2, (skinWordCount << 16) | VIF_UNPACK_V1_TO_BUFFER, morph->unpack[5]);
        }
        VifPacketWriter::UnpackV4(&g_vifPacketWriter, &quad, 1, PART_MORPH_COLOR_ADDRESS);
        VifPacketWriter::Pad(&g_vifPacketWriter);
        VifPacketWriter::Close(&g_vifPacketWriter, tag);
        VifPacketWriter::Refs(&g_vifPacketWriter, morph->qwc, morph->addr);
    }
}
