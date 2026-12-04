// SPDX-License-Identifier: CC0-1.0
// The globals many files read whose type is a class or a type of the existing headers: the
// world, the camera, the player, the constant vectors, the packet streams, the list heads.
// Written for this project from what retail's code does (build/swarm/st3/globals.tsv).
//
// One declaration each; a global defined in C stays defined where it is (the file named), and
// takes this type there. The records that have a type of their own are declared with it, in
// its header (game_progress.h, pad_record.h, memory_card.h, screen_fade.h, ...). D_0027B314 is list_iter.h's and
// the ScreenElement objects (D_0026E248, D_002701F8, ...) are screen_element.h's.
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
// (config/us/classes.tsv), and func_001D29C8 and func_001D31D0, which name it, are class 0x07's
// (methods.tsv). player.cpp defines it (= 0).
extern Player* g_player;

// The axes, in .rodata (global_tables.cpp defines them): read as whole vectors (lq). The
// identity matrix beside them is placed_object.h's, with Mat3.
extern const Vec4 g_unitXVector;  // 1 0 0 0
extern const Vec4 g_unitYVector;  // 0 1 0 0
extern const Vec4 g_unitZVector;  // 0 0 1 0
extern const Vec4 g_zeroVector;  // 0 0 0 0
extern const Vec4 g_unitScale;  // 1 1 1 0: a scale of one, and the factor of a box's corners

// The two packet streams (PacketWriter, packet_writer.h): 20 views of D_002622A8 in 6 files, 6 of D_00262280 in
// 4. Their objects are 0x24 and 0x28 bytes (the VIF writer ends with the count at 0x20, the GS
// writer, a GIF writer, with the entry count at 0x24): render_frame.cpp, which does not include
// this header, defines both at those sizes.
extern PacketWriter g_vifPacketWriter;
extern PacketWriter g_gsPacketWriter;

// The image records func_001B2BA8 and func_001B2CF8 allocate (func_0018D5C0: count * 0x18 and
// count * 0x20) and func_001690C0, func_00169780, func_001B2B50, func_001B2CA8 read: the 24- and
// 32-byte records of font.h. anim_record.cpp defines both pointers.
extern ImageRecord* g_imageRecordsA;
extern PaletteRecord* g_imageRecordsB;

// List heads (ObjectList, base_object.h), defined in render_frame.cpp (D_002626E8, D_002626F8 and D_00262708
// in target_lists.cpp, D_00264088 in player_state2.cpp): each label is 0xC bytes (D_00262300's and D_00264088's run to the next
// label with a word or a pad after them).
extern ObjectList g_deferredReleaseListA;
extern ObjectList g_deferredReleaseListB;
extern ObjectList g_deferredReleaseListC;
extern ObjectList g_targetCurveList;
extern ObjectList g_targetPointList;
extern ObjectList g_partList;       // its head is the first object of class 0x46 (func_00150298, func_0016A820)
extern ObjectList g_pointObjects;
// A list head (func_00152438(D_00269BA8, 0x38) sets it up, point_graph.cpp defines it): 0xC
// bytes like every other; its label runs to D_00269BC0 because switched_collider.cpp's .data
// starts there, after the linker's padding.
struct TargetVectorList {
    ObjectList list;            // 0x00
};
extern TargetVectorList g_targetVectors;

#endif
