// SPDX-License-Identifier: CC0-1.0
// The functions of retail's original assembly (config/us/original_asm.tsv) that several files
// call, declared once, so that every caller names the same symbol with the same parameters. The
// types are the ones their callers' code shows.
#ifndef ASM_FUNCTIONS_H
#define ASM_FUNCTIONS_H

#include "common.h"

typedef unsigned int u128 __attribute__((mode(TI)));

struct Collider;
struct FacePoint;
struct ImpulseRow;
struct LookSource;
struct Mat3;
struct Mat4A;
struct RangeRecord;
struct FaceTreeNode;
struct Vec4;
struct Jetpack;

void ComputeJetpackAnchor(Jetpack* self, Vec4* a, Vec4* b);
s32 IsPointInsideFaceTree(FaceTreeNode* self, FacePoint* value);
f32 SplitVectorAlongAxis(const Vec4* v, const Vec4* axis, Vec4* along, Vec4* rest);

// The library's memory, string and thread functions.
s32 CompareMemory(const void* a, const void* b, s32 n);
void* MoveMemory(void* dst, void* src, s32 size);
void RunThread(s32 thread, void* arg);
char* CopyStringBounded(char* dst, const char* src, s32 max);

#endif
