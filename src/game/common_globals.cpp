// SPDX-License-Identifier: CC0-1.0
// The game's uninitialized globals that no file defines: the heap's cursors, the thread stacks,
// the packet and movie buffers, the sound and drawing flags. The game kept them as common
// symbols, which the linker places at the end of .bss; config/cflags.tsv builds this file with
// -fconserve-space, so they are common symbols here too and take no space in the executable.
// Each keeps the alignment its readers need: the buffers DMA reads or writes sit on 64 or 128
// bytes, a thread stack on 16.
#include "common.h"
#include "cursor_animator.h"
#include "deferred_request.h"
#include "game_progress.h"
#include "list_iter.h"
#include "range_record.h"
#include "recursive_lock.h"
#include "remote_call_client.h"
#include "spr_transfer.h"
#include "world.h"

#define ALIGNED(n) __attribute__((aligned(n)))

// The value pools' reference counts and payload pools (value_pools.cpp).
u8* g_vectorPayloadRefCounts ALIGNED(16);
u8* g_matrixPayloadRefCounts;
u8* g_quadraticPayloadRefCounts;
u8* g_pairPayloadRefCounts;
u8* g_triplePayloadRefCounts;
FreeListPool g_vectorPayloadPool ALIGNED(8);
FreeListPool g_matrixPayloadPool ALIGNED(8);
FreeListPool g_quadraticPayloadPool ALIGNED(8);
FreeListPool g_pairPayloadPool ALIGNED(8);
FreeListPool g_triplePayloadPool ALIGNED(8);

// The list walks in progress (list_iter.h).
ListFrame* g_activeListFrames;

// The kernel library's last system call error (signal_calls.c).
s32 g_systemCallError;

// The IOP's command and sound bank clients (iop_commands.cpp).
RemoteCallClient g_iopCommandRpc ALIGNED(8);
RemoteCallClient g_iopBankLoadRpc ALIGNED(16);

// The range record the placed objects share (placed_object.cpp).
RangeRecord g_sharedRangeRecord ALIGNED(32);

// The sector the disc check reads (disc_access.cpp).
u8 g_discCheckSectorBuffer[0x800] ALIGNED(128);

// The game's progress, the block a memory card slot saves (game_progress.cpp).
GameProgress g_saveDataBlock ALIGNED(32);

// The textures queued for upload this frame (texture_upload.cpp).
FrameTarget g_meshQueueEntries[MESH_QUEUE_CAPACITY] ALIGNED(32);

// The display's clear packets (display.cpp).
u8 g_frameClearPacket[0x2C0] ALIGNED(32);
u8 g_depthClearPacket[0x2C0] ALIGNED(32);
u8 g_blackClearPacket[0x2C0] ALIGNED(32);

// The memory card's directory listing and the background job's stack (memory_card.cpp).
u8 g_cardDirectoryBuffer[0x480] ALIGNED(64);
u8 g_cardDirectoryPath[0x50] ALIGNED(64);
u8 g_backgroundJobStack[0x4000] ALIGNED(16);

// The heap's ends, cursors, marks and lock (heap.cpp).
s32 g_heapBottom ALIGNED(16);
u8* g_permanentCursor;
u8* g_frontResetMark;
u8* g_frontCursor;
u8* g_backCursor;
s32 g_heapTop;
RecursiveLock g_heapLock ALIGNED(8);
s32 g_backMarkIndex;
u8* g_backMarks[50] ALIGNED(8);

// The movie player's thread stack, buffers and packets (movie_player.cpp).
u8 g_movieDecodeThreadStack[0x1000] ALIGNED(128);
u8 g_packetBufferMemory[0x8040] ALIGNED(128);
u8 g_movieDataRingBuffer[0xC000] ALIGNED(64);
u8 g_movieDecoderWork[0xEBFC0] ALIGNED(64);
u8 g_movieVideoRingBuffer[0x30000] ALIGNED(64);
u8 g_moviePictureBuffer[0x12C000] ALIGNED(64);
u8 g_movieUploadPacket[0x1C280] ALIGNED(64);
u8 g_movieDrawPacket[0x120] ALIGNED(64);
u8 g_movieCrcTable[0x20CA0] ALIGNED(32);

// The VIF packet memory and the light capture's (render_frame.cpp).
u8 g_vifPacketMemory[0x66FC0] ALIGNED(128);
u8 g_lightCaptureMemory[0x20C00] ALIGNED(128);

// The deferred requests (deferred_request.h).
DeferredRequest g_deferredRequests[0x20000 / sizeof(DeferredRequest)] ALIGNED(128);

// What the group renderer has uploaded this frame (group_marker.cpp).
s32 g_colorCleared ALIGNED(16);
s32 g_depthCleared;
u32 g_cameraUploadedThisFrame;
s32 g_projectionConstantsUploaded;

// The sound banks, the looping sound entries and the music (sound_system.cpp).
s32 g_soundBankHandles[8] ALIGNED(16);
s32 g_soundBankLoaded[8] ALIGNED(16);
s32 g_soundEntryLoops[0xC10 / sizeof(s32)] ALIGNED(16);
s32 g_musicParams[0x60 / sizeof(s32)] ALIGNED(32);

// The scratchpad transfers' DMA chains (object_properties.cpp).
DmaTag g_sprChainTagsA[8] ALIGNED(64);
DmaTag g_sprChainTagsB[8] ALIGNED(64);

// The last footstep sound (turning_collider.cpp).
s32 g_lastFootstepSoundId ALIGNED(8);

// The render thread's stack (text_format.cpp).
u8 g_renderThreadStack[0x20000] ALIGNED(16);

// The memory check's place, what is left and its sum (world_update.cpp).
u32* g_memoryChecksumCursor ALIGNED(16);
s32 g_memoryChecksumRemaining;
u32 g_memoryChecksumValue ALIGNED(8);

// Mz. Ruby's spare timeline entry (mz_ruby_boss.cpp).
u8 g_mzRubySpareTimelineEntry[0x10] ALIGNED(32);

#ifdef VERSION_EU
// Whether the IOP command channel's debug prints are off (iop_commands.cpp).
s32 g_iopDebugPrintsOff;
#endif
