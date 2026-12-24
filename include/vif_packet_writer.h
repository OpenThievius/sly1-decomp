// SPDX-License-Identifier: CC0-1.0
// Inline writing of a DMA chain for VIF1, for what is drawn many times a frame: DMA tags, VIF codes and data go
// straight to a VIF writer's cursor. Its own DMA tag must be closed (CloseDmaTag): unlike AddDmaRefTag, AddDmaCallTag
// and what is written with them, these neither close it nor open it again, and keep no other state of the writer.
#ifndef VIF_PACKET_WRITER_H
#define VIF_PACKET_WRITER_H

#include "common.h"
#include "ee_registers.h"
#include "packet_writer.h"
#include "word_copy.h"

// UNPACK codes that write whole quadwords, or one word to a quadword, to the current VU1 buffer.
#define VIF_UNPACK_V4_TO_BUFFER \
    (VIF_CODE_UNPACK | VIF_UNPACK_V4_32 << VIF_UNPACK_FORMAT_SHIFT | VIF_UNPACK_TO_BUFFER | VIF_UNPACK_UNSIGNED)
#define VIF_UNPACK_V1_TO_BUFFER \
    (VIF_CODE_UNPACK | VIF_UNPACK_S_32 << VIF_UNPACK_FORMAT_SHIFT | VIF_UNPACK_TO_BUFFER | VIF_UNPACK_UNSIGNED)

namespace VifPacketWriter {
    // Opens a CNT tag whose count Close fills in.
    static inline u32* Open(VifWriter* w)
    {
        u32* tag = (u32*)w->cur;
        *(u64*)w->cur = DMA_TAG_CNT;
        w->cur += 16;
        return tag;
    }
    // A CNT tag of one quadword (its four VIF codes follow).
    static inline void OneQuadwordCnt(VifWriter* w)
    {
        *(u64*)w->cur = DMA_TAG_CNT | 1;
        w->cur += 16;
    }
    static inline void Word(VifWriter* w, u32 v)
    {
        *(u32*)w->cur = v;
        w->cur += 4;
    }
    // Copies size bytes, whole words.
    static inline void Copy(VifWriter* w, void* src, s32 size)
    {
        CopyWords(w->cur, src, size >> 2);
        w->cur += size;
    }
    // Pads the packet with NOPs to a quadword.
    static inline void Pad(VifWriter* w)
    {
        while ((uptr)w->cur & 0xF) {
            *(u32*)w->cur = 0;
            w->cur += 4;
        }
    }
    // Fills in the count of the tag Open returned, whose data must end on a quadword (Pad).
    static inline void Close(VifWriter* w, u32* tag)
    {
        *tag |= ((w->cur - (u8*)tag) >> 4) - 1;
    }
    // Sends qwc quadwords at an address by reference.
    static inline void Refs(VifWriter* w, s32 qwc, void* addr)
    {
        *(u64*)w->cur = DMA_TAG(DMA_TAG_REFS, qwc, addr);
        w->cur += 16;
    }
    // Sends the chain at an address up to its return tag.
    static inline void Call(VifWriter* w, void* addr)
    {
        *(u64*)w->cur = DMA_TAG(DMA_TAG_CALL, 0, addr);
        w->cur += 16;
    }
    // Ends a chain that is sent by a call tag.
    static inline void Return(VifWriter* w)
    {
        *(u64*)w->cur = DMA_TAG_RET;
        w->cur += 16;
    }
    // A quadword of its own that starts a microprogram (mscal is VIF_CODE_MSCAL or _MSCALF),
    // followed by the code `then` and two NOPs.
    static inline void StartMicroprogram(VifWriter* w, u32 mscal, u8* program, u32 then)
    {
        OneQuadwordCnt(w);
        Word(w, ((u32)program >> 3) | mscal);
        Word(w, then);
        Word(w, 0);
        Word(w, 0);
    }
    // Unpacks num quadwords from src to an address in the current buffer.
    static inline void UnpackV4(VifWriter* w, void* src, s32 num, u32 addr)
    {
        *(u32*)w->cur = (num << 16) | addr | VIF_UNPACK_V4_TO_BUFFER;
        w->cur += 4;
        Copy(w, src, num << 4);
    }
    // Unpacks size bytes from src: cmd is the unpack code without its address.
    static inline void UnpackAt(VifWriter* w, void* src, s32 size, u32 cmd, u32 addr)
    {
        Word(w, cmd | addr);
        Copy(w, src, size);
    }
}

#endif
