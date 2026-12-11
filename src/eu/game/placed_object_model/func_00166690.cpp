// SPDX-License-Identifier: CC0-1.0
#include "pal_screen_element.h"
// PAL: the portrait arc showing the part's object keeps its light at +0x58C (US +0x27C: PAL's screen
// elements are 0x310 bytes longer).
void DrawModelPart(PartDrawRequest* self)
{
    PartHeaderBatch header;
    void* lights[128];
    void* rangeRecords[16];
    ModelVifQuadword quad; // the strip's center in view space, then the morph targets' color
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
        if (part->portraitArc != 0) {
            lightCount = 1;
            staticLightCount = 1;
            lights[0] = ((PalPortraitArc*)part->portraitArc)->light;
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
    useCache = cache != 0 && (owner->cls->flags & 2) && owner->usesLightCache != 0;
    rangeRecordCount = 0;
    if (!useCache && (part->flags & 3)) {
        CollectRangeRecordsInReach(g_currentWorld, &self->center, 0x10, &rangeRecordCount, (RangeRecord**)rangeRecords, part->radius);
    }
    header.alphaScale = self->outerFade;
    header.f98 = 1;
    if (part->flags & 4) {
        header.w.worldValue = 1.0f;
    } else {
        header.w.worldValue = g_currentWorld->value;
    }
    batchCount = 0;

    // 4. The fast path: the header, then a call of the cached packet built for this VU1 buffer.
    if (cache != 0 && cache->chainQwc != 0 && (header.mode == -1 || header.mode == 0)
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
            VifPacketWriter::Word(&g_vifPacketWriter, g_vu1BufferBase | VIF_CODE_BASE);
            VifPacketWriter::Word(&g_vifPacketWriter, VIF_CODE_OFFSET);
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
        VifPacketWriter::Word(&g_vifPacketWriter, g_vu1BufferBase | VIF_CODE_BASE);
        VifPacketWriter::Word(&g_vifPacketWriter, VIF_CODE_OFFSET);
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
                VifPacketWriter::StartMicroprogram(&g_vifPacketWriter, VIF_CODE_MSCAL, g_litBatchSecondProgram, VIF_CODE_FLUSHE);
                if (part->link) {
                    VifPacketWriter::Call(&g_vifPacketWriter, strip->addr[2]);
                } else {
                    VifPacketWriter::Refs(&g_vifPacketWriter, strip->qwc[2], strip->addr[2]);
                }
                VifPacketWriter::StartMicroprogram(&g_vifPacketWriter, VIF_CODE_MSCAL, g_litBatchFinishProgram, VIF_CODE_FLUSHE);
                break;
            // Fresh lights (or the part's own): every light's packet.
            case 2:
            case 4:
                VifPacketWriter::Refs(&g_vifPacketWriter, strip->qwc[1], strip->addr[1]);
                for (k = 0; k < lightCount; k++) {
                    ConeVolume* light = (ConeVolume*)lights[k];
                    VifPacketWriter::Refs(&g_vifPacketWriter, light->packetSize, light->packet);
                }
                VifPacketWriter::StartMicroprogram(&g_vifPacketWriter, VIF_CODE_MSCAL, g_litBatchSecondProgram, VIF_CODE_FLUSHE);
                if (part->link) {
                    VifPacketWriter::Call(&g_vifPacketWriter, strip->addr[2]);
                } else {
                    VifPacketWriter::Refs(&g_vifPacketWriter, strip->qwc[2], strip->addr[2]);
                }
                VifPacketWriter::StartMicroprogram(&g_vifPacketWriter, VIF_CODE_MSCALF, g_litBatchFinishProgram, 0);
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
                VifPacketWriter::StartMicroprogram(&g_vifPacketWriter, VIF_CODE_MSCAL, g_litBatchSecondProgram, VIF_CODE_FLUSHE | VIF_CODE_INTERRUPT);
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
                    VifPacketWriter::StartMicroprogram(&g_vifPacketWriter, VIF_CODE_MSCAL, g_litBatchSecondProgram, 0);
                }
                if (part->link) {
                    VifPacketWriter::Call(&g_vifPacketWriter, strip->addr[2]);
                } else {
                    VifPacketWriter::Refs(&g_vifPacketWriter, strip->qwc[2], strip->addr[2]);
                }
                VifPacketWriter::StartMicroprogram(&g_vifPacketWriter, VIF_CODE_MSCALF, g_litBatchFinishProgram, 0);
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

    // 6. The morph targets, unless hidden: each with its bones, skin words and its color scaled by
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
        VifPacketWriter::Word(&g_vifPacketWriter, g_vu1BufferBase | VIF_CODE_BASE);
        VifPacketWriter::Word(&g_vifPacketWriter, VIF_CODE_OFFSET);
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
