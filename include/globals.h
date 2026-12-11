// SPDX-License-Identifier: CC0-1.0
// The globals many files read whose type is a class or a type of the existing headers: the
// world, the camera, the player, the constant vectors, the packet streams, the list heads.
// Written for this project from what retail's code does (matching/build/swarm/st3/globals.tsv).
//
// One declaration each; a global defined in C stays defined where it is (the file named), and
// takes this type there. The records that have a type of their own are declared with it, in
// its header (game_progress.h, pad_record.h, memory_card.h, screen_fade.h, ...). g_activeListFrames is list_iter.h's and
// the ScreenElement objects (g_gaugeBarElement, g_binocucomScreen, ...) are screen_element.h's.
#ifndef GLOBALS_H
#define GLOBALS_H

#include "base_object.h"
#include "placed_object.h"
#include "switched_collider.h"
#include "step_sequence.h"
#include "world.h"
#include "camera.h"
#include "packet_writer.h"
#include "font.h"

// The player, an object of class 0x07 (switched_collider.h): its views reach 0x2758..0x275C, inside the class's
// 0x2BF0 bytes and past the 0x720 of its parent 0x06; no class derives from 0x07
// (matching/config/us/classes.tsv), and SelectPowerUp and SetStunActive, which name it, are class 0x07's
// (methods.tsv). player.cpp defines it (= 0).
extern Player* g_player;

// The axes, in .rodata (global_tables.cpp defines them): read as whole vectors (lq). The
// identity matrix beside them is placed_object.h's, with Mat3.
extern const Vec4 g_unitXVector;  // 1 0 0 0
extern const Vec4 g_unitYVector;  // 0 1 0 0
extern const Vec4 g_unitZVector;  // 0 0 1 0
extern const Vec4 g_zeroVector;   // 0 0 0 0
extern const Vec4 g_unitScale;    // 1 1 1 0: a scale of one, and the factor of a box's corners

// The two packet streams (PacketWriter, packet_writer.h): 20 views of g_vifPacketWriter in 6 files, 6 of g_gsPacketWriter in
// 4. Their objects are 0x24 and 0x28 bytes (the VIF writer ends with the count at 0x20, the GS
// writer, a GIF writer, with the entry count at 0x24): render_frame.cpp, which does not include
// this header, defines both at those sizes.
extern PacketWriter g_vifPacketWriter;
extern PacketWriter g_gsPacketWriter;

// The image records LoadImageRecordsB and LoadImageRecordsA allocate (AllocateZeroedFrontMemory: count * 0x18 and
// count * 0x20) and PlaceMaskedImages, UploadImagesByMask, ReadImageRecordB, ReadImageRecordA read: the 24- and
// 32-byte records of font.h. anim_record.cpp defines both pointers.
extern ImageRecord* g_imageRecordsA;
extern PaletteRecord* g_imageRecordsB;

// List heads (ObjectList, base_object.h), defined in render_frame.cpp (g_targetCurveList, g_targetPointList and g_partList
// in target_lists.cpp, g_pointObjects in player_state2.cpp): each label is 0xC bytes (g_deferredReleaseListC's and g_pointObjects's run to the next
// label with a word or a pad after them).
extern ObjectList g_deferredReleaseListA;
extern ObjectList g_deferredReleaseListB;
extern ObjectList g_deferredReleaseListC;
extern ObjectList g_targetCurveList;
extern ObjectList g_targetPointList;
extern ObjectList g_partList;       // the class 0x3A parts, linked at ListedCollisionPart::listLink (SelectEarliestPooledObject)
extern ObjectList g_pointObjects;
// A list head (SetListLinkOffset(g_targetVectors, 0x38) sets it up, target_vector.cpp defines it): 0xC
// bytes like every other; its label runs to g_followZRamp because switched_collider.cpp's .data
// starts there, after the linker's padding.
struct TargetVectorList {
    ObjectList list;            // 0x00
};
extern TargetVectorList g_targetVectors;

#endif
