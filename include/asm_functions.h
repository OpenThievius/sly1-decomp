// SPDX-License-Identifier: CC0-1.0
// The functions of retail's original assembly (layout/us/original_asm.tsv) that several files
// call, declared once, so that every caller names the same symbol with the same parameters. The
// types are the ones their callers' code shows.
#ifndef ASM_FUNCTIONS_H
#define ASM_FUNCTIONS_H

#include "common.h"

typedef unsigned int u128 __attribute__((mode(TI)));

struct Collider;
struct ImpulseRow;
struct LookSource;
struct Mat3;
struct Mat4A;
struct RangeRecord;
struct FaceTreeNode;
struct Vec4;
struct Jetpack;


// The library's memory, string and thread functions.
extern "C" s32 CompareMemory(const void* a, const void* b, s32 n);
extern "C" void* MoveMemory(void* dst, void* src, s32 size);
extern "C" void RunThread(s32 thread, void* arg);
extern "C" char* CopyStringBounded(char* dst, const char* src, s32 max);

#endif
